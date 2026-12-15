#pragma once

#include "nethub/core/EventBus.hpp"
#include "nethub/core/Logger.hpp"
#include "nethub/core/Settings.hpp"
#include "nethub/hotspot/CapabilityCheck.hpp"
#include "nethub/hotspot/ClientMonitor.hpp"
#include "nethub/hotspot/MobileHotspot.hpp"
#include "nethub/hotspot/WifiDirectAp.hpp"

#include <atomic>
#include <mutex>
#include <string>
#include <vector>

namespace nethub::hotspot {

enum class ActiveHotspotMode {
    None,
    OnlineMobileHotspot,
    OfflineWifiDirect,
};

struct HotspotStatus {
    bool active{false};
    ActiveHotspotMode mode{ActiveHotspotMode::None};
    std::string ssid;
    std::string ip_address;
    std::string error_message;
    std::vector<ConnectedClient> clients;
};

class HotspotManager {
public:
    HotspotManager(nethub::core::SettingsStore& settings,
                   nethub::core::EventBus& event_bus,
                   nethub::core::Logger& logger);
    ~HotspotManager();

    [[nodiscard]] HotspotCapabilities CheckCapabilities() const;
    bool Start();
    void Stop();
    [[nodiscard]] HotspotStatus Status() const;

private:
    nethub::core::SettingsStore& settings_;
    nethub::core::EventBus& event_bus_;
    nethub::core::Logger& logger_;

    MobileHotspot mobile_hotspot_;
    WifiDirectAp wifi_direct_ap_;

    mutable std::mutex mutex_;
    HotspotStatus status_;
};

}  // namespace nethub::hotspot
