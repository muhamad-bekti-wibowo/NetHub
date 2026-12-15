#include "AppController.hpp"

#include "nethub/hotspot/ClientMonitor.hpp"

#include <nlohmann/json.hpp>

namespace nethub::app {

AppController::AppController() = default;

AppController::~AppController() {
    Shutdown();
}

void AppController::Initialize() {
    if (initialized_) return;

    paths_.EnsureDirectoriesExist();
    logger_ = std::make_unique<nethub::core::Logger>(paths_.LogsDir(), 30);
    settings_ = std::make_unique<nethub::core::SettingsStore>(paths_.SettingsPath());
    settings_->Load();

    db_ = std::make_unique<nethub::core::Database>(paths_.DatabasePath());
    db_->Migrate();

    downloads_ = std::make_unique<nethub::download::DownloadManager>(
        *db_, *settings_, event_bus_, *logger_);
    ftp_users_ = std::make_unique<nethub::ftp::UserStore>(*db_);
    ftp_server_ = std::make_unique<nethub::ftp::FtpServer>(*ftp_users_, event_bus_, *logger_);
    hotspot_ = std::make_unique<nethub::hotspot::HotspotManager>(*settings_, event_bus_, *logger_);

    // Older builds created "nethub"/"nethub123". Disable it while it still has that password.
    if (auto user = ftp_users_->Authenticate("nethub", "nethub123")) {
        ftp_users_->UpdatePermissions(user->username, user->root_path, user->can_read,
                                      user->can_write, user->can_delete, false);
        logger_->Warn("FTP", "Disabled account 'nethub' with the default password");
    }

    downloads_->Start();
    pipe_server_.Start([this](std::string_view req) { return HandlePipeRequest(req); });

    initialized_ = true;
    logger_->Info("App", "NetHub core engines initialized");
}

void AppController::Shutdown() {
    if (!initialized_) return;

    pipe_server_.Stop();
    if (hotspot_thread_.joinable()) hotspot_thread_.join();
    if (ftp_server_) ftp_server_->Stop();
    if (hotspot_) hotspot_->Stop();
    if (downloads_) downloads_->Stop();
    if (logger_) logger_->Info("App", "NetHub core engines shut down");

    initialized_ = false;
}

std::string AppController::LanIp() const {
    const auto hs = hotspot_->Status();
    if (hs.active && !hs.ip_address.empty()) {
        return hs.ip_address;
    }
    return nethub::hotspot::ClientMonitor::FindLanIp();
}

bool AppController::StartFtpUsingCurrentSettings() {
    std::scoped_lock lock(ftp_mutex_);
    const auto cfg = settings_->Get();
    nethub::ftp::FtpServerConfig fcfg;
    fcfg.port = cfg.ftp_port;
    fcfg.passive_port_start = cfg.ftp_passive_port_start;
    fcfg.passive_port_end = cfg.ftp_passive_port_end;
    fcfg.bind_ip = cfg.ftp_bind_ip;
    fcfg.mdns_name = cfg.ftp_mdns_name;
    fcfg.allow_anonymous = cfg.ftp_allow_anonymous;
    fcfg.anonymous_root = cfg.download_dir;

    // advertise_ip stays empty: PASV answers with the address each client connected to.
    fcfg.mdns_ip = LanIp();

    return ftp_server_->Start(fcfg);
}

void AppController::StopFtp() {
    std::scoped_lock lock(ftp_mutex_);
    if (ftp_server_) {
        ftp_server_->Stop();
    }
}

bool AppController::StartHotspotAndSyncFtp() {
    if (!hotspot_->Start()) {
        return false;
    }
    if (ftp_server_ && ftp_server_->IsRunning()) {
        StartFtpUsingCurrentSettings();
    }
    return true;
}

void AppController::StopHotspot() {
    if (hotspot_) {
        hotspot_->Stop();
    }
}

void AppController::ToggleHotspotAsync() {
    if (hotspot_busy_.exchange(true)) return;
    if (hotspot_thread_.joinable()) hotspot_thread_.join();
    hotspot_thread_ = std::thread([this] {
        try {
            if (hotspot_->Status().active) {
                StopHotspot();
            } else {
                StartHotspotAndSyncFtp();
            }
        } catch (const std::exception& ex) {
            logger_->Error("Hotspot", ex.what());
        } catch (...) {
            logger_->Error("Hotspot", "Unknown hotspot error");
        }
        hotspot_busy_ = false;
        const auto st = hotspot_->Status();
        event_bus_.Publish(nethub::core::HotspotStatusEvent{
            st.active, "", st.ssid, st.ip_address, st.error_message});
    });
}

void AppController::SetOnShowRequested(std::function<void()> callback) {
    std::scoped_lock lock(show_mutex_);
    on_show_ = std::move(callback);
}

std::string AppController::HandlePipeRequest(std::string_view request_json) {
    try {
        const auto j = nlohmann::json::parse(request_json);
        const std::string type = j.value("type", "");
        if (type == "show") {
            std::scoped_lock lock(show_mutex_);
            if (on_show_) on_show_();
            return R"({"ok":true})";
        }
        if (type == "add_download") {
            if (!settings_->Get().browser_integration) {
                return R"({"ok":false,"error":"Browser integration is disabled"})";
            }
            nethub::download::AddDownloadRequest req;
            req.url = j.value("url", "");
            req.filename = j.value("filename", "");
            req.cookies = j.value("cookies", "");
            req.referrer = j.value("referrer", "");
            req.start_immediately = true;
            if (req.url.empty()) {
                return R"({"ok":false,"error":"Missing url"})";
            }
            const int64_t id = downloads_->AddDownload(req);
            return nlohmann::json({{"ok", true}, {"downloadId", id}}).dump();
        }
        if (type == "ping") {
            return R"({"ok":true,"appRunning":true})";
        }
    } catch (const std::exception& ex) {
        return nlohmann::json({{"ok", false}, {"error", ex.what()}}).dump();
    }
    return R"({"ok":false,"error":"Unknown request"})";
}

}  // namespace nethub::app
