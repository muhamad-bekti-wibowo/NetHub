#pragma once

#include "nethub/core/Database.hpp"
#include "nethub/core/EventBus.hpp"
#include "nethub/core/Logger.hpp"
#include "nethub/core/Paths.hpp"
#include "nethub/core/Settings.hpp"
#include "nethub/download/DownloadManager.hpp"
#include "nethub/ftp/FtpServer.hpp"
#include "nethub/ftp/UserStore.hpp"
#include "nethub/hotspot/HotspotManager.hpp"
#include "nethub/platform/PipeServer.hpp"

#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>
#include <string>
#include <string_view>

namespace nethub::app {

class AppController {
public:
    AppController();
    ~AppController();

    void Initialize();
    void Shutdown();

    [[nodiscard]] nethub::core::Paths& Paths() noexcept { return paths_; }
    [[nodiscard]] nethub::core::Logger& Logger() noexcept { return *logger_; }
    [[nodiscard]] nethub::core::SettingsStore& Settings() noexcept { return *settings_; }
    [[nodiscard]] nethub::core::Database& Database() noexcept { return *db_; }
    [[nodiscard]] nethub::core::EventBus& EventBus() noexcept { return event_bus_; }
    [[nodiscard]] nethub::download::DownloadManager& Downloads() noexcept { return *downloads_; }
    [[nodiscard]] nethub::ftp::UserStore& FtpUsers() noexcept { return *ftp_users_; }
    [[nodiscard]] nethub::ftp::FtpServer& Ftp() noexcept { return *ftp_server_; }
    [[nodiscard]] nethub::hotspot::HotspotManager& Hotspot() noexcept { return *hotspot_; }

    [[nodiscard]] std::string LanIp() const;
    bool StartFtpUsingCurrentSettings();
    void StopFtp();

    bool StartHotspotAndSyncFtp();
    void StopHotspot();
    // Hotspot calls block on WinRT, so the UI and tray must use this.
    void ToggleHotspotAsync();
    [[nodiscard]] bool IsHotspotBusy() const noexcept { return hotspot_busy_; }

    // Called when a second NetHub instance asks this one to show itself.
    void SetOnShowRequested(std::function<void()> callback);

private:
    std::string HandlePipeRequest(std::string_view request_json);

    nethub::core::Paths paths_;
    nethub::core::EventBus event_bus_;
    std::unique_ptr<nethub::core::Logger> logger_;
    std::unique_ptr<nethub::core::SettingsStore> settings_;
    std::unique_ptr<nethub::core::Database> db_;
    std::unique_ptr<nethub::download::DownloadManager> downloads_;
    std::unique_ptr<nethub::ftp::UserStore> ftp_users_;
    std::unique_ptr<nethub::ftp::FtpServer> ftp_server_;
    std::unique_ptr<nethub::hotspot::HotspotManager> hotspot_;
    nethub::platform::PipeServer pipe_server_;
    bool initialized_{false};
    std::recursive_mutex ftp_mutex_;
    std::thread hotspot_thread_;
    std::atomic<bool> hotspot_busy_{false};
    std::mutex show_mutex_;
    std::function<void()> on_show_;
};

}  // namespace nethub::app
