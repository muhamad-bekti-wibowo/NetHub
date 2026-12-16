#include "nethub/core/Settings.hpp"
#include "nethub/core/Paths.hpp"
#include "nethub/core/PathUtils.hpp"

#include <fstream>
#include <nlohmann/json.hpp>

namespace nethub::core {

namespace {

int ToInt(HotspotPreference pref) noexcept {
    return static_cast<int>(pref);
}

HotspotPreference ToHotspotPref(int v) noexcept {
    switch (v) {
        case 1:
            return HotspotPreference::OnlineOnly;
        case 2:
            return HotspotPreference::OfflineOnly;
        default:
            return HotspotPreference::Auto;
    }
}

nlohmann::json Serialize(const AppSettings& s) {
    return nlohmann::json{
        {"download_dir", s.download_dir},
        {"default_segments", s.default_segments},
        {"max_concurrent_downloads", s.max_concurrent_downloads},
        {"global_speed_limit_bps", s.global_speed_limit_bps},
        {"per_download_speed_limit_bps", s.per_download_speed_limit_bps},
        {"ftp_port", s.ftp_port},
        {"ftp_passive_port_start", s.ftp_passive_port_start},
        {"ftp_passive_port_end", s.ftp_passive_port_end},
        {"ftp_bind_ip", s.ftp_bind_ip},
        {"ftp_mdns_name", s.ftp_mdns_name},
        {"ftp_allow_anonymous", s.ftp_allow_anonymous},
        {"hotspot_mode", ToInt(s.hotspot_mode)},
        {"hotspot_ssid", s.hotspot_ssid},
        {"hotspot_password", s.hotspot_password},
        {"hotspot_band", s.hotspot_band},
        {"hotspot_profiles", [&] {
             nlohmann::json arr = nlohmann::json::array();
             for (const auto& p : s.hotspot_profiles) arr.push_back({{"ssid", p.ssid}, {"password", p.password}});
             return arr;
         }()},
        {"autostart", s.autostart},
        {"theme", s.theme},
        {"browser_integration", s.browser_integration},
        {"categorize_downloads", s.categorize_downloads},
        {"category_folders", s.category_folders},
    };
}

void Deserialize(const nlohmann::json& j, AppSettings& s) {
    if (j.contains("download_dir") && j["download_dir"].is_string()) {
        s.download_dir = j["download_dir"].get<std::string>();
    }
    if (j.contains("default_segments") && j["default_segments"].is_number_unsigned()) {
        s.default_segments = j["default_segments"].get<uint32_t>();
    }
    if (j.contains("max_concurrent_downloads") &&
        j["max_concurrent_downloads"].is_number_unsigned()) {
        s.max_concurrent_downloads = j["max_concurrent_downloads"].get<uint32_t>();
    }
    if (j.contains("global_speed_limit_bps") && j["global_speed_limit_bps"].is_number_unsigned()) {
        s.global_speed_limit_bps = j["global_speed_limit_bps"].get<uint64_t>();
    }
    if (j.contains("per_download_speed_limit_bps") &&
        j["per_download_speed_limit_bps"].is_number_unsigned()) {
        s.per_download_speed_limit_bps = j["per_download_speed_limit_bps"].get<uint64_t>();
    }
    if (j.contains("ftp_port") && j["ftp_port"].is_number_unsigned()) {
        s.ftp_port = j["ftp_port"].get<uint16_t>();
    }
    if (j.contains("ftp_passive_port_start") && j["ftp_passive_port_start"].is_number_unsigned()) {
        s.ftp_passive_port_start = j["ftp_passive_port_start"].get<uint16_t>();
    }
    if (j.contains("ftp_passive_port_end") && j["ftp_passive_port_end"].is_number_unsigned()) {
        s.ftp_passive_port_end = j["ftp_passive_port_end"].get<uint16_t>();
    }
    if (j.contains("ftp_bind_ip") && j["ftp_bind_ip"].is_string()) {
        s.ftp_bind_ip = j["ftp_bind_ip"].get<std::string>();
    }
    if (j.contains("ftp_mdns_name") && j["ftp_mdns_name"].is_string()) {
        s.ftp_mdns_name = j["ftp_mdns_name"].get<std::string>();
    }
    if (j.contains("ftp_allow_anonymous") && j["ftp_allow_anonymous"].is_boolean()) {
        s.ftp_allow_anonymous = j["ftp_allow_anonymous"].get<bool>();
    }
    if (j.contains("hotspot_mode") && j["hotspot_mode"].is_number_integer()) {
        s.hotspot_mode = ToHotspotPref(j["hotspot_mode"].get<int>());
    }
    if (j.contains("hotspot_ssid") && j["hotspot_ssid"].is_string()) {
        s.hotspot_ssid = j["hotspot_ssid"].get<std::string>();
    }
    if (j.contains("hotspot_password") && j["hotspot_password"].is_string()) {
        s.hotspot_password = j["hotspot_password"].get<std::string>();
    }
    if (j.contains("hotspot_band") && j["hotspot_band"].is_number_integer()) {
        const int band = j["hotspot_band"].get<int>();
        s.hotspot_band = (band >= 0 && band <= 3) ? band : 0;
    }
    if (j.contains("hotspot_profiles") && j["hotspot_profiles"].is_array() &&
        j["hotspot_profiles"].size() == s.hotspot_profiles.size()) {
        for (size_t i = 0; i < s.hotspot_profiles.size(); ++i) {
            const auto& p = j["hotspot_profiles"][i];
            if (p.is_object() && p.value("ssid", std::string{}).size() > 0 && p.contains("password") &&
                p["password"].is_string()) {
                s.hotspot_profiles[i] = {p["ssid"].get<std::string>(), p["password"].get<std::string>()};
            }
        }
    } else {
        // File lama (satu SSID/password untuk semua): dipakai untuk Otomatis dan band yang sedang dipilih.
        s.hotspot_profiles[0] = {s.hotspot_ssid, s.hotspot_password};
        s.hotspot_profiles[static_cast<size_t>(s.hotspot_band)] = {s.hotspot_ssid, s.hotspot_password};
    }
    {
        const auto& active = s.hotspot_profiles[static_cast<size_t>(s.hotspot_band)];
        s.hotspot_ssid = active.ssid;
        s.hotspot_password = active.password;
    }
    if (j.contains("autostart") && j["autostart"].is_boolean()) {
        s.autostart = j["autostart"].get<bool>();
    }
    if (j.contains("theme") && j["theme"].is_string()) {
        s.theme = j["theme"].get<std::string>();
    }
    if (j.contains("browser_integration") && j["browser_integration"].is_boolean()) {
        s.browser_integration = j["browser_integration"].get<bool>();
    }
    if (j.contains("categorize_downloads") && j["categorize_downloads"].is_boolean()) {
        s.categorize_downloads = j["categorize_downloads"].get<bool>();
    }
    if (j.contains("category_folders") && j["category_folders"].is_object()) {
        s.category_folders.clear();
        for (const auto& [k, v] : j["category_folders"].items()) {
            if (v.is_string()) {
                s.category_folders.emplace(k, v.get<std::string>());
            }
        }
    }
}

bool WriteSettingsFile(const std::filesystem::path& path, const AppSettings& settings) {
    std::error_code ec;
    if (path.has_parent_path()) {
        std::filesystem::create_directories(path.parent_path(), ec);
    }

    auto tmp_path = path;
    tmp_path += ".tmp";

    {
        std::ofstream ofs(tmp_path, std::ios::binary | std::ios::trunc);
        if (!ofs.is_open()) {
            return false;
        }
        ofs << Serialize(settings).dump(2) << '\n';
        if (!ofs.good()) {
            return false;
        }
    }

    std::filesystem::rename(tmp_path, path, ec);
    if (ec) {
        std::filesystem::remove(path, ec);
        ec.clear();
        std::filesystem::rename(tmp_path, path, ec);
    }
    return !ec;
}

}  // namespace

SettingsStore::SettingsStore(std::filesystem::path settings_path)
    : path_(std::move(settings_path)), current_(CreateDefaults()) {}

AppSettings SettingsStore::CreateDefaults() {
    AppSettings defaults;
    defaults.download_dir = PathToUtf8(Paths::DefaultDownloadsDir());
    return defaults;
}

bool SettingsStore::Load() {
    std::scoped_lock lock(mutex_);
    std::error_code ec;
    if (!std::filesystem::exists(path_, ec)) {
        current_ = CreateDefaults();
        return WriteSettingsFile(path_, current_);
    }

    try {
        std::ifstream ifs(path_, std::ios::binary);
        if (!ifs.is_open()) {
            return false;
        }
        nlohmann::json j = nlohmann::json::parse(ifs);
        AppSettings loaded = CreateDefaults();
        Deserialize(j, loaded);
        current_ = std::move(loaded);
        return true;
    } catch (...) {
        current_ = CreateDefaults();
        return false;
    }
}

bool SettingsStore::Save() const {
    AppSettings copy;
    {
        std::scoped_lock lock(mutex_);
        copy = current_;
    }
    return WriteSettingsFile(path_, copy);
}

AppSettings SettingsStore::Get() const {
    std::scoped_lock lock(mutex_);
    return current_;
}

void SettingsStore::Update(std::function<void(AppSettings&)> mutator) {
    AppSettings snapshot;
    std::vector<ChangeCallback> cbs;
    {
        std::scoped_lock lock(mutex_);
        mutator(current_);
        snapshot = current_;
        WriteSettingsFile(path_, current_);
        cbs.reserve(listeners_.size());
        for (const auto& [_, fn] : listeners_) {
            cbs.push_back(fn);
        }
    }
    for (const auto& fn : cbs) {
        if (fn) fn(snapshot);
    }
}

void SettingsStore::Set(AppSettings new_settings) {
    Update([&](AppSettings& dst) { dst = std::move(new_settings); });
}

uint64_t SettingsStore::OnChanged(ChangeCallback cb) {
    std::scoped_lock lock(mutex_);
    uint64_t id = ++next_cb_id_;
    listeners_.emplace(id, std::move(cb));
    return id;
}

void SettingsStore::RemoveListener(uint64_t id) {
    std::scoped_lock lock(mutex_);
    listeners_.erase(id);
}

}  // namespace nethub::core
