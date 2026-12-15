#pragma once

#include <cstdint>
#include <filesystem>
#include <string>

namespace nethub::platform {

class FirewallClient {
public:
    static bool AddFtpRules(const std::filesystem::path& elevated_exe_path,
                            uint16_t ftp_port,
                            uint16_t passive_start,
                            uint16_t passive_end);

    static bool RemoveFtpRules(const std::filesystem::path& elevated_exe_path);
};

class Autostart {
public:
    static bool IsEnabled();
    static bool SetEnabled(bool enabled, const std::filesystem::path& exe_path);
};

}  // namespace nethub::platform
