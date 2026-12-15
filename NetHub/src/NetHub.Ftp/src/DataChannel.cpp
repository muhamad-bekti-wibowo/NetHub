#include "nethub/ftp/DataChannel.hpp"
#include "nethub/ftp/SocketWait.hpp"

#include <charconv>
#include <vector>

namespace nethub::ftp {

namespace {

std::optional<int> ParseInt(std::string_view sv) {
    int val = 0;
    const auto [ptr, ec] = std::from_chars(sv.data(), sv.data() + sv.size(), val);
    if (ec != std::errc{} || ptr != sv.data() + sv.size()) {
        return std::nullopt;
    }
    return val;
}

}  // namespace

DataChannel::DataChannel(asio::io_context& io, uint16_t passive_start, uint16_t passive_end)
    : io_(io), passive_start_(passive_start), passive_end_(passive_end) {}

std::optional<uint16_t> DataChannel::OpenPassive(const std::string& bind_ip) {
    Close();

    std::error_code ec;
    const auto addr = bind_ip.empty() ? asio::ip::address(asio::ip::address_v4::any())
                                      : asio::ip::make_address(bind_ip, ec);
    if (ec) {
        return std::nullopt;
    }

    auto try_bind = [&](uint16_t port) -> std::optional<uint16_t> {
        auto acc = std::make_unique<asio::ip::tcp::acceptor>(io_);
        std::error_code open_ec;
        acc->open(addr.is_v6() ? asio::ip::tcp::v6() : asio::ip::tcp::v4(), open_ec);
        if (open_ec) return std::nullopt;
        acc->set_option(asio::ip::tcp::acceptor::reuse_address(true), open_ec);
        acc->bind(asio::ip::tcp::endpoint(addr, port), open_ec);
        if (open_ec) return std::nullopt;
        acc->listen(1, open_ec);
        if (open_ec) return std::nullopt;
        const uint16_t actual_port = acc->local_endpoint(open_ec).port();
        if (open_ec) return std::nullopt;
        acceptor_ = std::move(acc);
        mode_ = DataMode::Passive;
        return actual_port;
    };

    if (passive_start_ > 0 && passive_end_ >= passive_start_) {
        for (uint16_t p = passive_start_; p <= passive_end_; ++p) {
            if (auto bound = try_bind(p)) {
                return bound;
            }
            if (p == 65535) break;
        }
    }

    return try_bind(0);
}

bool DataChannel::ConfigurePort(std::string_view arg) {
    Close();
    std::vector<int> nums;
    size_t start = 0;
    while (start <= arg.size()) {
        size_t comma = arg.find(',', start);
        std::string_view token =
            (comma == std::string_view::npos) ? arg.substr(start) : arg.substr(start, comma - start);
        auto parsed = ParseInt(token);
        if (!parsed || *parsed < 0 || *parsed > 255) {
            return false;
        }
        nums.push_back(*parsed);
        if (comma == std::string_view::npos) break;
        start = comma + 1;
    }

    if (nums.size() != 6) {
        return false;
    }

    active_ip_ = std::to_string(nums[0]) + "." + std::to_string(nums[1]) + "." +
                 std::to_string(nums[2]) + "." + std::to_string(nums[3]);
    active_port_ = static_cast<uint16_t>((nums[4] << 8) | nums[5]);
    mode_ = DataMode::Active;
    return active_port_ > 0;
}

bool DataChannel::ConfigureEprt(std::string_view arg) {
    Close();
    if (arg.size() < 7) {
        return false;
    }
    const char delim = arg.front();
    std::vector<std::string_view> parts;
    size_t pos = 1;
    for (int i = 0; i < 3; ++i) {
        size_t next = arg.find(delim, pos);
        if (next == std::string_view::npos) {
            return false;
        }
        parts.push_back(arg.substr(pos, next - pos));
        pos = next + 1;
    }
    if (parts[0] != "1" && parts[0] != "2") {
        return false;
    }
    auto port_val = ParseInt(parts[2]);
    if (!port_val || *port_val <= 0 || *port_val > 65535) {
        return false;
    }
    std::error_code ec;
    asio::ip::make_address(parts[1], ec);
    if (ec) {
        return false;
    }
    active_ip_.assign(parts[1]);
    active_port_ = static_cast<uint16_t>(*port_val);
    mode_ = DataMode::Active;
    return true;
}

std::unique_ptr<asio::ip::tcp::socket> DataChannel::OpenConnection(std::error_code& ec,
                                                                   const std::string& client_ip,
                                                                   const std::atomic<bool>& abort) {
    ec.clear();
    auto sock = std::make_unique<asio::ip::tcp::socket>(io_);
    if (mode_ == DataMode::Passive && acceptor_) {
        if (!WaitSocket(acceptor_->native_handle(), false, std::chrono::seconds(15), abort)) {
            ec = asio::error::timed_out;
            return nullptr;
        }
        acceptor_->accept(*sock, ec);
        if (ec) {
            return nullptr;
        }
        const auto peer = sock->remote_endpoint(ec);
        if (ec || peer.address().to_string() != client_ip) {
            ec = asio::error::access_denied;
            return nullptr;
        }
    } else if (mode_ == DataMode::Active && !active_ip_.empty() && active_port_ > 0) {
        const auto addr = asio::ip::make_address(active_ip_, ec);
        if (ec) {
            return nullptr;
        }
        sock->connect(asio::ip::tcp::endpoint(addr, active_port_), ec);
        if (ec) {
            return nullptr;
        }
    } else {
        ec = asio::error::not_connected;
        return nullptr;
    }
    const DWORD send_timeout_ms = 60'000;
    ::setsockopt(sock->native_handle(), SOL_SOCKET, SO_SNDTIMEO,
                 reinterpret_cast<const char*>(&send_timeout_ms), sizeof(send_timeout_ms));
    return sock;
}

void DataChannel::Close() {
    if (acceptor_) {
        std::error_code ec;
        acceptor_->close(ec);
        acceptor_.reset();
    }
    mode_ = DataMode::None;
    active_ip_.clear();
    active_port_ = 0;
}

std::string DataChannel::FormatPasvAddress(std::string_view ip, uint16_t port) {
    std::string dotted(ip);
    for (char& ch : dotted) {
        if (ch == '.') ch = ',';
    }
    const uint16_t p1 = port / 256;
    const uint16_t p2 = port % 256;
    return dotted + "," + std::to_string(p1) + "," + std::to_string(p2);
}

}  // namespace nethub::ftp
