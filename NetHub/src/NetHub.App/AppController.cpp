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

    // Ensure at least one default FTP user exists on fresh install
    if (ftp_users_->ListUsers().empty()) {
        ftp_users_->CreateUser(
            "nethub", "nethub123", settings_->Get().download_dir, true, true, false);
    }

    downloads_->Start();
    pipe_server_.Start([this](std::string_view req) { return HandlePipeRequest(req); });

    initialized_ = true;
    logger_->Info("App", "NetHub core engines initialized");
}

void AppController::Shutdown() {
    if (!initialized_) return;

    pipe_server_.Stop();
    if (ftp_server_) ftp_server_->Stop();
    if (hotspot_) hotspot_->Stop();
    if (downloads_) downloads_->Stop();
    if (logger_) logger_->Info("App", "NetHub core engines shut down");

    initialized_ = false;
}

bool AppController::StartFtpUsingCurrentSettings() {
    const auto cfg = settings_->Get();
    nethub::ftp::FtpServerConfig fcfg;
    fcfg.port = cfg.ftp_port;
    fcfg.passive_port_start = cfg.ftp_passive_port_start;
    fcfg.passive_port_end = cfg.ftp_passive_port_end;
    fcfg.bind_ip = cfg.ftp_bind_ip;
    fcfg.mdns_name = cfg.ftp_mdns_name;
    fcfg.allow_anonymous = cfg.ftp_allow_anonymous;
    fcfg.anonymous_root = cfg.download_dir;

    const auto hs = hotspot_->Status();
    if (hs.active && !hs.ip_address.empty()) {
        fcfg.advertise_ip = hs.ip_address;
        if (fcfg.bind_ip == "0.0.0.0" || fcfg.bind_ip.empty()) {
            fcfg.bind_ip = "0.0.0.0";
        }
    } else if (cfg.ftp_bind_ip != "0.0.0.0" && !cfg.ftp_bind_ip.empty()) {
        fcfg.advertise_ip = cfg.ftp_bind_ip;
    } else {
        fcfg.advertise_ip = "127.0.0.1";
    }

    return ftp_server_->Start(fcfg);
}

void AppController::StopFtp() {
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

std::string AppController::HandlePipeRequest(std::string_view request_json) {
    try {
        const auto j = nlohmann::json::parse(request_json);
        const std::string type = j.value("type", "");
        if (type == "add_download") {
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
