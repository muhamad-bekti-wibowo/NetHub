#include "FtpSessionImpl.hpp"

#include <algorithm>
#include <istream>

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
    SendLine("220 NetHub FTP Server ready.");
    ReadLoop();
}

void FtpSession::Stop() {
    if (closed_.exchange(true)) {
        return;
    }
    data_channel_.Close();
    std::error_code ec;
    control_socket_.shutdown(asio::ip::tcp::socket::shutdown_both, ec);
    control_socket_.close(ec);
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

void FtpSession::ReadLoop() {
    auto self = shared_from_this();
    asio::async_read_until(
        control_socket_,
        read_buf_,
        '\n',
        [this, self](std::error_code ec, size_t) {
            if (ec || closed_) {
                server_.RemoveSession(id_);
                return;
            }

            std::istream is(&read_buf_);
            std::string line;
            std::getline(is, line);

            if (auto parsed = CommandParser::Parse(line)) {
                DispatchCommand(*parsed);
            }

            if (!closed_) {
                ReadLoop();
            } else {
                server_.RemoveSession(id_);
            }
        });
}

void FtpSession::DispatchCommand(const ParsedCommand& cmd) {
    bool should_close = false;
    if (HandleAuthCommand(cmd, should_close)) {
        if (should_close) {
            Stop();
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

    const unsigned int thread_count = 3;
    workers_.reserve(thread_count);
    for (unsigned int i = 0; i < thread_count; ++i) {
        workers_.emplace_back([this] { io_.run(); });
    }

    if (!config_.mdns_name.empty()) {
        mdns_.Start(config_.mdns_name, bound_port_.load(),
                    config_.advertise_ip.empty() ? "127.0.0.1" : config_.advertise_ip);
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

    if (acceptor_) {
        std::error_code ec;
        acceptor_->close(ec);
    }

    {
        std::scoped_lock lock(sessions_mutex_);
        for (auto& wp : sessions_) {
            if (auto sp = wp.lock()) {
                sp->Stop();
            }
        }
        sessions_.clear();
    }

    io_.stop();
    for (auto& t : workers_) {
        if (t.joinable()) {
            t.join();
        }
    }
    workers_.clear();
    acceptor_.reset();
    bound_port_ = 0;

    event_bus_.Publish(nethub::core::FtpStatusEvent{false, 0, "", "FTP Server stopped"});
    logger_.Info("FTP", "Stopped");
}

std::vector<ActiveFtpSessionInfo> FtpServer::ActiveSessions() const {
    std::scoped_lock lock(sessions_mutex_);
    std::vector<ActiveFtpSessionInfo> out;
    for (const auto& wp : sessions_) {
        if (auto sp = wp.lock()) {
            out.push_back(sp->Snapshot());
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
            {
                std::scoped_lock lock(sessions_mutex_);
                sessions_.push_back(session);
            }
            session->Start();
        }
        if (running_) {
            DoAccept();
        }
    });
}

void FtpServer::RemoveSession(uint64_t session_id) {
    std::scoped_lock lock(sessions_mutex_);
    sessions_.erase(
        std::remove_if(sessions_.begin(), sessions_.end(),
                       [session_id](const std::weak_ptr<FtpSession>& wp) {
                           auto sp = wp.lock();
                           return !sp || sp->Snapshot().session_id == session_id;
                       }),
        sessions_.end());
}

}  // namespace nethub::ftp
