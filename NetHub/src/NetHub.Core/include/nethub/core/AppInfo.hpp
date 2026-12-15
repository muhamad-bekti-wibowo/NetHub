#pragma once

#include <string_view>

namespace nethub::core {

struct AppInfo {
    static constexpr std::string_view kName = "NetHub";
    static constexpr std::string_view kVersion = "1.0.0";
    static constexpr std::string_view kAuthor = "Muhamad Bekti Wibowo";
    static constexpr std::string_view kCredit = "mbektiw.my.id";
    static constexpr std::string_view kWebsite = "https://mbektiw.my.id";
    static constexpr std::string_view kDescription =
        "Multi-segment Download Manager, FTP Server, dan Hotspot WiFi";
};

}  // namespace nethub::core
