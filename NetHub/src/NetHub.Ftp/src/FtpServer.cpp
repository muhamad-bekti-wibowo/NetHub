#include "FtpSessionImpl.hpp"
#include "nethub/ftp/SocketWait.hpp"

#include <algorithm>
#include <array>

namespace nethub::ftp {

FtpSession::FtpSession(uint64_t id,
                       asio::ip::tcp::socket socket,
                       FtpServer& server,
                       const FtpServerConfig& config)
    : id_(id),
      control_socket_(std::move(socket)),
      server_(server),
      config_(config),
      data_channel_(server.io_, config.passive_port_start, config.passive_port_end) {
    std::error_code ec;
    const auto ep = control_socket_.remote_endpoint(ec);
    if (!ec) {
        client_ip_ = ep.address().to_string();
    }
}

void FtpSession::Start() {
    thread_ = std::thread([self = shared_from_this()] { self->Run(); });
}

void FtpSession::Stop() {
    closed_ = true;
}

void FtpSession::Join() {
    if (thread_.joinable()) {
        thread_.join();
    }
}

ActiveFtpSessionInfo FtpSession::Snapshot() const {
    std::scoped_lock lock(state_mutex_);
    return ActiveFtpSessionInfo{
        id_,
        client_ip_,
        authenticated_ ? user_.username : std::string{},
        current_dir_,
    };
}

void FtpSession::SendLine(std::string_view line) {
    if (closed_) return;
    std::string msg(line);
    msg.append("\r\n");
    std::error_code ec;
    asio::write(control_socket_, asio::buffer(msg), ec);
}

std::string FtpSession::AdvertiseIp() const {
    if (!config_.advertise_ip.empty() && config_.advertise_ip != "0.0.0.0") {
        return config_.advertise_ip;
    }
    std::error_code ec;
    const auto ep = control_socket_.local_endpoint(ec);
    if (!ec) {
        return ep.address().to_string();
    }
    return "127.0.0.1";
}

// One thread per client: a slow transfer never blocks the other clients.
void FtpSession::Run() {
    constexpr size_t kMaxLineBytes = 8192;
    try {
        SendLine("220 NetHub FTP Server ready.");
        std::string pending;
        std::array<char, 1024> chunk{};
        while (!closed_) {
            const auto newline = pending.find('\n');
            if (newline != std::string::npos) {
                const std::string line = pending.substr(0, newline);
                pending.erase(0, newline + 1);
                if (auto parsed = CommandParser::Parse(line)) {
                    DispatchCommand(*parsed);
                }
                continue;
            }
            if (pending.size() > kMaxLineBytes) {
                SendLine("500 Perintah terlalu panjang.");
                break;
            }
            if (!WaitSocket(control_socket_.native_handle(), false, std::chrono::seconds(300),
                            closed_)) {
                break;
            }
            std::error_code ec;
            const size_t n = control_socket_.read_some(asio::buffer(chunk), ec);
            if (ec) break;
            pending.append(chunk.data(), n);
        }
    } catch (const std::exception& ex) {
        server_.logger_.Error("FTP", std::string("Session error: ") + ex.what());
    }
    closed_ = true;
    data_channel_.Close();
    std::error_code ec;
    control_socket_.shutdown(asio::ip::tcp::socket::shutdown_both, ec);
    control_socket_.close(ec);
    done_ = true;
}

void FtpSession::DispatchCommand(const ParsedCommand& cmd) {
    bool should_close = false;
    if (HandleAuthCommand(cmd, should_close)) {
        if (should_close) {
            closed_ = true;
        }
        return;
    }

    if (cmd.verb == "FEAT" || cmd.verb == "NOOP" || cmd.verb == "SYST" || cmd.verb == "OPTS") {
        HandleInfoCommand(cmd);
        return;
    }

    if (!authenticated_) {
        SendLine("530 Silakan login terlebih dahulu.");
        return;
    }

    if (HandleInfoCommand(cmd)) return;
    if (HandleNavCommand(cmd)) return;
    if (HandleTransferCommand(cmd)) return;
    if (HandleFileCommand(cmd)) return;

    SendLine("502 Command '" + cmd.verb + "' tidak diimplementasikan.");
}

FtpServer::FtpServer(UserStore& users, nethub::core::EventBus& event_bus, nethub::core::Logger& logger)
    : users_(users), event_bus_(event_bus), logger_(logger) {}

FtpServer::~FtpServer() {
    Stop();
}

bool FtpServer::Start(const FtpServerConfig& config) {
    Stop();
    config_ = config;
    io_.restart();

    std::error_code ec;
    const auto addr = config_.bind_ip.empty()
                          ? asio::ip::address(asio::ip::address_v4::any())
                          : asio::ip::make_address(config_.bind_ip, ec);
    if (ec) {
        logger_.Error("FTP", "Invalid bind IP: " + config_.bind_ip);
        return false;
    }

    acceptor_ = std::make_unique<asio::ip::tcp::acceptor>(io_);
    acceptor_->open(addr.is_v6() ? asio::ip::tcp::v6() : asio::ip::tcp::v4(), ec);
    if (ec) {
        logger_.Error("FTP", "Acceptor open failed: " + ec.message());
        return false;
    }
    acceptor_->set_option(asio::ip::tcp::acceptor::reuse_address(true), ec);
    acceptor_->bind(asio::ip::tcp::endpoint(addr, config_.port), ec);
    if (ec) {
        logger_.Error("FTP", "Acceptor bind failed on port " + std::to_string(config_.port) + ": " + ec.message());
        acceptor_.reset();
        return false;
    }
    acceptor_->listen(asio::socket_base::max_listen_connections, ec);
    if (ec) {
        acceptor_.reset();
        return false;
    }

    bound_port_ = acceptor_->local_endpoint().port();
    running_ = true;

    DoAccept();

    workers_.emplace_back([this] { io_.run(); });  // accepts only

    if (!config_.mdns_name.empty()) {
        mdns_.Start(config_.mdns_name, bound_port_.load(),
                    config_.mdns_ip.empty() ? "127.0.0.1" : config_.mdns_ip);
    }

    event_bus_.Publish(nethub::core::FtpStatusEvent{
        true, bound_port_.load(), config_.bind_ip, "FTP Server running"});
    logger_.Info("FTP", "Started on " + config_.bind_ip + ":" + std::to_string(bound_port_.load()));
    return true;
}

void FtpServer::Stop() {
    if (!running_.exchange(false)) {
        return;
    }

    mdns_.Stop();

    io_.stop();
    for (auto& t : workers_) {
        if (t.joinable()) {
            t.join();
        }
    }
    workers_.clear();
    acceptor_.reset();

    std::vector<std::shared_ptr<FtpSession>> sessions;
    {
        std::scoped_lock lock(sessions_mutex_);
        sessions.swap(sessions_);
    }
    for (auto& s : sessions) s->Stop();
    for (auto& s : sessions) s->Join();
    bound_port_ = 0;

    event_bus_.Publish(nethub::core::FtpStatusEvent{false, 0, "", "FTP Server stopped"});
    logger_.Info("FTP", "Stopped");
}

std::vector<ActiveFtpSessionInfo> FtpServer::ActiveSessions() const {
    std::scoped_lock lock(sessions_mutex_);
    std::vector<ActiveFtpSessionInfo> out;
    for (const auto& session : sessions_) {
        if (!session->Done()) {
            out.push_back(session->Snapshot());
        }
    }
    return out;
}

void FtpServer::DoAccept() {
    if (!running_ || !acceptor_) {
        return;
    }
    acceptor_->async_accept([this](std::error_code ec, asio::ip::tcp::socket socket) {
        if (!ec && running_) {
            const uint64_t sid = next_session_id_.fetch_add(1);
            auto session = std::make_shared<FtpSession>(sid, std::move(socket), *this, config_);
            std::vector<std::shared_ptr<FtpSession>> finished;
            {
                std::scoped_lock lock(sessions_mutex_);
                ReapSessionsLocked(finished);
                if (sessions_.size() < kMaxSessions) {
                    sessions_.push_back(session);
                    session->Start();
                }  // else: dropping the last reference closes the connection
            }
            for (auto& s : finished) s->Join();
        }
        if (running_) {
            DoAccept();
        }
    });
}

void FtpServer::ReapSessionsLocked(std::vector<std::shared_ptr<FtpSession>>& finished) {
    std::erase_if(sessions_, [&](const std::shared_ptr<FtpSession>& s) {
        if (!s->Done()) return false;
        finished.push_back(s);
        return true;
    });
}

}  // namespace nethub::ftp
