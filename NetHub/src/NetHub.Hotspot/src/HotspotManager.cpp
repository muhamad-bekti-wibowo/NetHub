#include "nethub/hotspot/HotspotManager.hpp"

namespace nethub::hotspot {

HotspotManager::HotspotManager(nethub::core::SettingsStore& settings,
                               nethub::core::EventBus& event_bus,
                               nethub::core::Logger& logger)
    : settings_(settings), event_bus_(event_bus), logger_(logger) {}

HotspotManager::~HotspotManager() {
    Stop();
}

HotspotCapabilities HotspotManager::CheckCapabilities() const {
    return CapabilityCheck::Probe();
}

bool HotspotManager::Start() {
    Stop();
    const auto cfg = settings_.Get();

    bool use_online = false;
    switch (cfg.hotspot_mode) {
        case nethub::core::HotspotPreference::OnlineOnly:
            use_online = true;
            break;
        case nethub::core::HotspotPreference::OfflineOnly:
            use_online = false;
            break;
        case nethub::core::HotspotPreference::Auto:
            use_online = CapabilityCheck::HasInternetConnection();
            break;
    }

    std::string err;
    bool ok = false;
    ActiveHotspotMode chosen_mode = ActiveHotspotMode::None;

    if (use_online) {
        ok = mobile_hotspot_.Start(cfg.hotspot_ssid, cfg.hotspot_password, cfg.hotspot_band, err);
        if (ok) {
            chosen_mode = ActiveHotspotMode::OnlineMobileHotspot;
        } else if (cfg.hotspot_mode == nethub::core::HotspotPreference::Auto) {
            logger_.Warn("Hotspot", "Online Mobile Hotspot unavailable, falling back to Wi-Fi Direct: " + err);
            err.clear();
            ok = wifi_direct_ap_.Start(cfg.hotspot_ssid, cfg.hotspot_password, err);
            if (ok) {
                chosen_mode = ActiveHotspotMode::OfflineWifiDirect;
            }
        }
    } else {
        if (cfg.hotspot_band != 0) {
            logger_.Warn("Hotspot", "Pilihan band diabaikan: Wi-Fi Direct tidak bisa memilih band.");
        }
        ok = wifi_direct_ap_.Start(cfg.hotspot_ssid, cfg.hotspot_password, err);
        if (ok) {
            chosen_mode = ActiveHotspotMode::OfflineWifiDirect;
        }
    }

    std::string ip;
    if (ok) {
        ip = ClientMonitor::FindHotspotAdapterIp(chosen_mode == ActiveHotspotMode::OfflineWifiDirect);
    }

    {
        std::scoped_lock lock(mutex_);
        status_.active = ok;
        status_.mode = chosen_mode;
        status_.ssid = cfg.hotspot_ssid;
        status_.ip_address = ip;
        status_.error_message = err;
    }

    const std::string mode_str =
        chosen_mode == ActiveHotspotMode::OnlineMobileHotspot
            ? "Online (Mobile Hotspot)"
            : (chosen_mode == ActiveHotspotMode::OfflineWifiDirect ? "Offline (Wi-Fi Direct)" : "Off");

    event_bus_.Publish(nethub::core::HotspotStatusEvent{
        ok, mode_str, cfg.hotspot_ssid, ip, ok ? "Hotspot active" : err});

    if (ok) {
        logger_.Info("Hotspot", "Started " + mode_str + " SSID=" + cfg.hotspot_ssid + " IP=" + ip);
    } else {
        logger_.Error("Hotspot", "Start failed: " + err);
    }

    return ok;
}

void HotspotManager::Stop() {
    mobile_hotspot_.Stop();
    wifi_direct_ap_.Stop();

    bool was_active = false;
    {
        std::scoped_lock lock(mutex_);
        was_active = status_.active;
        status_ = HotspotStatus{};
    }

    if (was_active) {
        event_bus_.Publish(nethub::core::HotspotStatusEvent{false, "Off", "", "", "Hotspot stopped"});
        logger_.Info("Hotspot", "Stopped");
    }
}

HotspotStatus HotspotManager::Status() const {
    HotspotStatus snap;
    {
        std::scoped_lock lock(mutex_);
        snap = status_;
    }
    if (snap.active) {
        snap.ip_address = ClientMonitor::FindHotspotAdapterIp(
            snap.mode == ActiveHotspotMode::OfflineWifiDirect);
        std::string prefix;
        auto last_dot = snap.ip_address.rfind('.');
        if (last_dot != std::string::npos) {
            prefix = snap.ip_address.substr(0, last_dot + 1);
        }
        snap.clients = ClientMonitor::EnumerateClients(prefix);
    }
    return snap;
}

}  // namespace nethub::hotspot
