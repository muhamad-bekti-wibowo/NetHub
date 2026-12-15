#pragma once

#include "nethub/core/EventBus.hpp"
#include "nethub/core/Logger.hpp"
#include "nethub/core/Settings.hpp"
#include "nethub/ftp/MdnsAdvertiser.hpp"
#include "nethub/ftp/UserStore.hpp"

#include <asio.hpp>
#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace nethub::ftp {

struct FtpServerConfig {
    uint16_t port{2121};
    uint16_t passive_port_start{50000};
    uint16_t passive_port_end{50100};
    std::string bind_ip{"0.0.0.0"};
    std::string advertise_ip{"127.0.0.1"};
    std::string mdns_name{"nethub"};
    bool allow_anonymous{false};
    std::string anonymous_root;
};

struct ActiveFtpSessionInfo {
    uint64_t session_id{0};
    std::string client_ip;
    std::string username;
    std::string current_dir;
};

class FtpSession;

class FtpServer {
public:
    FtpServer(UserStore& users, nethub::core::EventBus& event_bus, nethub::core::Logger& logger);
    ~FtpServer();

    FtpServer(const FtpServer&) = delete;
    FtpServer& operator=(const FtpServer&) = delete;

    bool Start(const FtpServerConfig& config);
    void Stop();

    [[nodiscard]] bool IsRunning() const noexcept { return running_.load(); }
    [[nodiscard]] uint16_t BoundPort() const noexcept { return bound_port_.load(); }
    [[nodiscard]] std::vector<ActiveFtpSessionInfo> ActiveSessions() const;

private:
    void DoAccept();
    void RemoveSession(uint64_t session_id);

    friend class FtpSession;

    UserStore& users_;
    nethub::core::EventBus& event_bus_;
    nethub::core::Logger& logger_;

    FtpServerConfig config_;
    std::atomic<bool> running_{false};
    std::atomic<uint16_t> bound_port_{0};
    std::atomic<uint64_t> next_session_id_{1};

    asio::io_context io_;
    std::unique_ptr<asio::ip::tcp::acceptor> acceptor_;
    std::vector<std::thread> workers_;
    MdnsAdvertiser mdns_;

    mutable std::mutex sessions_mutex_;
    std::vector<std::weak_ptr<FtpSession>> sessions_;
};

}  // namespace nethub::ftp
