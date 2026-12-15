#pragma once

#include <string>

namespace nethub::hotspot {

struct HotspotCapabilities {
    bool has_wifi_adapter{false};
    bool mobile_hotspot_supported{false};
    bool wifi_direct_supported{false};
    bool hosted_network_supported{false};
    std::string wifi_adapter_name;
    std::string diagnostic_message;
};

class CapabilityCheck {
public:
    [[nodiscard]] static HotspotCapabilities Probe();
    [[nodiscard]] static bool HasInternetConnection();
};

}  // namespace nethub::hotspot
