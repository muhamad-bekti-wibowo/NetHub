#pragma once

#include "AppController.hpp"

#include <functional>
#include <string>
#include <vector>

namespace nethub::app::vm {

class FtpViewModel {
public:
    explicit FtpViewModel(AppController& controller);
    ~FtpViewModel();

    void SetOnUpdated(std::function<void()> callback);

    bool ToggleServer();
    [[nodiscard]] bool IsRunning() const;
    [[nodiscard]] uint16_t Port() const;
    [[nodiscard]] std::string FtpUrl() const;
    [[nodiscard]] std::string QrSvg() const;

    [[nodiscard]] std::vector<nethub::ftp::FtpUser> Users() const;
    bool AddOrUpdateUser(const std::string& username,
                         const std::string& password,
                         const std::string& root_path,
                         bool can_read,
                         bool can_write,
                         bool can_delete);
    bool DeleteUser(const std::string& username);

    [[nodiscard]] std::vector<nethub::ftp::ActiveFtpSessionInfo> ActiveSessions() const;
    [[nodiscard]] std::vector<nethub::ftp::TransferLogEntry> TransferLogs() const;

private:
    AppController& controller_;
    uint64_t sub_id_{0};
    std::function<void()> on_updated_;
};

}  // namespace nethub::app::vm
