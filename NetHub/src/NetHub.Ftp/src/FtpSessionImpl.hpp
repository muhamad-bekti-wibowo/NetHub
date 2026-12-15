#pragma once

#include "nethub/ftp/CommandParser.hpp"
#include "nethub/ftp/DataChannel.hpp"
#include "nethub/ftp/FtpServer.hpp"
#include "nethub/ftp/UserStore.hpp"
#include "nethub/ftp/VirtualFs.hpp"

#include <asio.hpp>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <thread>

namespace nethub::ftp {

class FtpSession : public std::enable_shared_from_this<FtpSession> {
public:
    FtpSession(uint64_t id,
               asio::ip::tcp::socket socket,
               FtpServer& server,
               const FtpServerConfig& config);

    void Start();
    void Stop();  // asks the session thread to end; safe from any thread
    void Join();
    [[nodiscard]] bool Done() const noexcept { return done_; }

    [[nodiscard]] ActiveFtpSessionInfo Snapshot() const;

    void SendLine(std::string_view line);
    bool HandleAuthCommand(const ParsedCommand& cmd, bool& should_close);
    bool HandleInfoCommand(const ParsedCommand& cmd);
    bool HandleNavCommand(const ParsedCommand& cmd);
    bool HandleTransferCommand(const ParsedCommand& cmd);
    bool HandleFileCommand(const ParsedCommand& cmd);

private:
    void Run();
    void DispatchCommand(const ParsedCommand& cmd);
    std::string AdvertiseIp() const;

    friend bool HandleAuth(FtpSession&, const ParsedCommand&, bool&);

    uint64_t id_;
    asio::ip::tcp::socket control_socket_;
    FtpServer& server_;
    const FtpServerConfig& config_;
    std::thread thread_;
    std::atomic<bool> done_{false};

    mutable std::mutex state_mutex_;
    std::string client_ip_;
    bool authenticated_{false};
    bool is_anonymous_{false};
    std::string pending_user_;
    FtpUser user_{};
    std::unique_ptr<VirtualFs> vfs_;
    std::string current_dir_{"/"};
    std::string rename_from_;
    char transfer_type_{'I'};
    bool utf8_enabled_{true};
    uint64_t restart_offset_{0};
    DataChannel data_channel_;
    std::atomic<bool> closed_{false};
};

}  // namespace nethub::ftp
