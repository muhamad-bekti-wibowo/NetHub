#pragma once

#include <string>
#include <vector>

namespace nethub::hotspot {

struct ConnectedClient {
    std::string mac_address;
    std::string ip_address;
    std::string hostname;
};

class ClientMonitor {
public:
    [[nodiscard]] static std::vector<ConnectedClient> EnumerateClients(
        std::string_view hotspot_subnet_prefix = {});
    [[nodiscard]] static std::string FindHotspotAdapterIp(bool offline_wifi_direct);
};

}  // namespace nethub::hotspot
