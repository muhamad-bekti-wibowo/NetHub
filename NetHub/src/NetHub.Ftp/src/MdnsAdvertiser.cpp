#include "nethub/ftp/MdnsAdvertiser.hpp"

#include <array>
#include <cctype>
#include <vector>

namespace nethub::ftp {

namespace {

void WriteUint16BE(std::vector<uint8_t>& buf, uint16_t v) {
    buf.push_back(static_cast<uint8_t>((v >> 8) & 0xFF));
    buf.push_back(static_cast<uint8_t>(v & 0xFF));
}

void WriteUint32BE(std::vector<uint8_t>& buf, uint32_t v) {
    buf.push_back(static_cast<uint8_t>((v >> 24) & 0xFF));
    buf.push_back(static_cast<uint8_t>((v >> 16) & 0xFF));
    buf.push_back(static_cast<uint8_t>((v >> 8) & 0xFF));
    buf.push_back(static_cast<uint8_t>(v & 0xFF));
}

void WriteDnsName(std::vector<uint8_t>& buf, const std::vector<std::string_view>& labels) {
    for (const auto label : labels) {
        buf.push_back(static_cast<uint8_t>(label.size()));
        buf.insert(buf.end(), label.begin(), label.end());
    }
    buf.push_back(0);
}

void AppendResourceRecord(std::vector<uint8_t>& pkt,
                          const std::vector<std::string_view>& name_labels,
                          uint16_t rtype,
                          uint16_t rclass,
                          uint32_t ttl,
                          const std::vector<uint8_t>& rdata) {
    WriteDnsName(pkt, name_labels);
    WriteUint16BE(pkt, rtype);
    WriteUint16BE(pkt, rclass);
    WriteUint32BE(pkt, ttl);
    WriteUint16BE(pkt, static_cast<uint16_t>(rdata.size()));
    pkt.insert(pkt.end(), rdata.begin(), rdata.end());
}

}  // namespace

MdnsAdvertiser::~MdnsAdvertiser() {
    Stop();
}

bool MdnsAdvertiser::IsValidInstanceName(std::string_view name) {
    if (name.empty() || name.size() > 63) {
        return false;
    }
    if (name.front() == '-' || name.back() == '-') {
        return false;
    }
    for (unsigned char c : name) {
        if (!std::isalnum(c) && c != '-') {
            return false;
        }
    }
    return true;
}

bool MdnsAdvertiser::Start(std::string_view instance_name, uint16_t port, std::string_view ip_address) {
    Stop();
    if (!IsValidInstanceName(instance_name)) {
        return false;
    }

    std::error_code ec;
    const auto addr = asio::ip::make_address_v4(ip_address, ec);
    if (ec) {
        return false;
    }

    instance_name_.assign(instance_name);
    port_ = port;
    ip_address_ = addr.to_string();

    io_.restart();
    socket_ = std::make_unique<asio::ip::udp::socket>(io_);
    socket_->open(asio::ip::udp::v4(), ec);
    if (ec) {
        socket_.reset();
        return false;
    }

    socket_->set_option(asio::ip::udp::socket::reuse_address(true), ec);
    socket_->bind(asio::ip::udp::endpoint(asio::ip::address_v4::any(), 5353), ec);
    if (ec) {
        // Fallback to ephemeral port if 5353 cannot be bound exclusively
        ec.clear();
        socket_->bind(asio::ip::udp::endpoint(asio::ip::address_v4::any(), 0), ec);
    }
    socket_->set_option(
        asio::ip::multicast::join_group(asio::ip::make_address_v4("224.0.0.251")), ec);

    running_ = true;
    SendAnnouncement(120);
    thread_ = std::thread(&MdnsAdvertiser::RunLoop, this);
    return true;
}

void MdnsAdvertiser::Stop() {
    if (!running_.exchange(false)) {
        return;
    }
    if (socket_ && socket_->is_open()) {
        SendAnnouncement(0);  // Goodbye packet
        std::error_code ec;
        socket_->close(ec);
    }
    io_.stop();
    if (thread_.joinable()) {
        thread_.join();
    }
    socket_.reset();
}

void MdnsAdvertiser::RunLoop() {
    std::array<uint8_t, 1500> buf{};
    asio::ip::udp::endpoint sender;

    auto last_announce = std::chrono::steady_clock::now();
    while (running_) {
        std::error_code ec;
        if (socket_ && socket_->available(ec) > 0) {
            const size_t n = socket_->receive_from(asio::buffer(buf), sender, 0, ec);
            if (!ec && n >= 12) {
                const uint16_t flags = static_cast<uint16_t>((buf[2] << 8) | buf[3]);
                const bool is_query = (flags & 0x8000U) == 0;
                if (is_query) {
                    SendAnnouncement(120);
                }
            }
        }

        const auto now = std::chrono::steady_clock::now();
        if (now - last_announce >= std::chrono::seconds(45)) {
            SendAnnouncement(120);
            last_announce = now;
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
}

void MdnsAdvertiser::SendAnnouncement(uint32_t ttl) {
    if (!socket_ || !socket_->is_open()) {
        return;
    }

    std::error_code ec;
    const auto ipv4 = asio::ip::make_address_v4(ip_address_, ec);
    if (ec) {
        return;
    }

    std::vector<uint8_t> pkt;
    pkt.reserve(256);

    // DNS Header: ID=0, Flags=0x8400 (Response + Authoritative), QD=0, AN=4, NS=0, AR=0
    WriteUint16BE(pkt, 0);
    WriteUint16BE(pkt, 0x8400);
    WriteUint16BE(pkt, 0);
    WriteUint16BE(pkt, 4);
    WriteUint16BE(pkt, 0);
    WriteUint16BE(pkt, 0);

    const std::string host_label = instance_name_;
    const std::vector<std::string_view> service_type{"_ftp", "_tcp", "local"};
    const std::vector<std::string_view> instance_fqdn{instance_name_, "_ftp", "_tcp", "local"};
    const std::vector<std::string_view> host_fqdn{host_label, "local"};

    // 1. PTR: _ftp._tcp.local -> <instance>._ftp._tcp.local
    std::vector<uint8_t> ptr_rdata;
    WriteDnsName(ptr_rdata, instance_fqdn);
    AppendResourceRecord(pkt, service_type, 12 /*PTR*/, 1 /*IN*/, ttl, ptr_rdata);

    // 2. SRV: <instance>._ftp._tcp.local -> <host>.local:port
    std::vector<uint8_t> srv_rdata;
    WriteUint16BE(srv_rdata, 0);
    WriteUint16BE(srv_rdata, 0);
    WriteUint16BE(srv_rdata, port_);
    WriteDnsName(srv_rdata, host_fqdn);
    AppendResourceRecord(pkt, instance_fqdn, 33 /*SRV*/, 0x8001 /*IN+flush*/, ttl, srv_rdata);

    // 3. TXT: <instance>._ftp._tcp.local
    std::vector<uint8_t> txt_rdata;
    const std::string_view txt = "app=NetHub";
    txt_rdata.push_back(static_cast<uint8_t>(txt.size()));
    txt_rdata.insert(txt_rdata.end(), txt.begin(), txt.end());
    AppendResourceRecord(pkt, instance_fqdn, 16 /*TXT*/, 0x8001, ttl, txt_rdata);

    // 4. A: <host>.local -> IPv4
    const auto bytes = ipv4.to_bytes();
    std::vector<uint8_t> a_rdata(bytes.begin(), bytes.end());
    AppendResourceRecord(pkt, host_fqdn, 1 /*A*/, 0x8001, ttl, a_rdata);

    const asio::ip::udp::endpoint mcast_ep(asio::ip::make_address_v4("224.0.0.251"), 5353);
    socket_->send_to(asio::buffer(pkt), mcast_ep, 0, ec);
}

}  // namespace nethub::ftp
