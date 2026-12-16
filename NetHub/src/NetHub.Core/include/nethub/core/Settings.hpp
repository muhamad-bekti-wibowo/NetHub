#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace nethub::core {

enum class HotspotPreference {
    Auto = 0,
    OnlineOnly = 1,
    OfflineOnly = 2,
};

struct HotspotProfile {
    std::string ssid;
    std::string password;
};

struct AppSettings {
    std::string download_dir;
    uint32_t default_segments{8};
    uint32_t max_concurrent_downloads{3};
    uint64_t global_speed_limit_bps{0};
    uint64_t per_download_speed_limit_bps{0};

    uint16_t ftp_port{2121};
    uint16_t ftp_passive_port_start{50000};
    uint16_t ftp_passive_port_end{50100};
    std::string ftp_bind_ip{"0.0.0.0"};
    std::string ftp_mdns_name{"nethub"};
    bool ftp_allow_anonymous{false};

    HotspotPreference hotspot_mode{HotspotPreference::Auto};
    std::string hotspot_ssid{"NetHub-Share"};
    std::string hotspot_password{"NetHub1234"};
    int hotspot_band{0};  // 0=Auto, 1=2.4 GHz, 2=5 GHz, 3=6 GHz (hanya Mobile Hotspot)
    // SSID + password terpisah untuk tiap band (indeks sama dengan hotspot_band).
    // hotspot_ssid/hotspot_password selalu berisi profil band yang sedang dipilih.
    std::array<HotspotProfile, 4> hotspot_profiles{{
        {"NetHub-Share", "NetHub1234"},
        {"NetHub-2.4G", "NetHub1234"},
        {"NetHub-5G", "NetHub1234"},
        {"NetHub-6G", "NetHub1234"},
    }};

    bool autostart{false};
    std::string theme{"System"};
    bool browser_integration{true};
    bool categorize_downloads{true};
    std::unordered_map<std::string, std::string> category_folders{
        {"Video", "Video"},
        {"Music", "Music"},
        {"Programs", "Programs"},
        {"Documents", "Documents"},
        {"Compressed", "Compressed"},
    };
};

class SettingsStore {
public:
    using ChangeCallback = std::function<void(const AppSettings&)>;

    explicit SettingsStore(std::filesystem::path settings_path);

    bool Load();
    bool Save() const;

    [[nodiscard]] AppSettings Get() const;
    void Update(std::function<void(AppSettings&)> mutator);
    void Set(AppSettings new_settings);

    uint64_t OnChanged(ChangeCallback cb);
    void RemoveListener(uint64_t id);

    [[nodiscard]] static AppSettings CreateDefaults();

private:
    std::filesystem::path path_;
    mutable std::mutex mutex_;
    AppSettings current_;
    uint64_t next_cb_id_{0};
    std::unordered_map<uint64_t, ChangeCallback> listeners_;
};

}  // namespace nethub::core
