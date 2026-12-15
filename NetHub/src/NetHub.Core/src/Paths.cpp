#include "nethub/core/Paths.hpp"

#include <ShlObj.h>
#include <Windows.h>
#include <memory>

namespace nethub::core {

namespace {

struct CoTaskMemDeleter {
    void operator()(wchar_t* ptr) const noexcept {
        if (ptr) {
            CoTaskMemFree(ptr);
        }
    }
};

std::filesystem::path GetKnownFolder(REFKNOWNFOLDERID folder_id,
                                     const std::filesystem::path& fallback) {
    wchar_t* raw_path = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(folder_id, KF_FLAG_DEFAULT, nullptr, &raw_path)) &&
        raw_path != nullptr) {
        std::unique_ptr<wchar_t, CoTaskMemDeleter> guard(raw_path);
        return std::filesystem::path(guard.get());
    }
    return fallback;
}

}  // namespace

Paths::Paths(std::filesystem::path root_override) {
    if (!root_override.empty()) {
        data_dir_ = std::move(root_override);
    } else {
        auto local_app_data =
            GetKnownFolder(FOLDERID_LocalAppData, std::filesystem::temp_directory_path());
        data_dir_ = local_app_data / "NetHub";
    }
}

std::filesystem::path Paths::LogsDir() const {
    return data_dir_ / "logs";
}

std::filesystem::path Paths::SettingsPath() const {
    return data_dir_ / "settings.json";
}

std::filesystem::path Paths::DatabasePath() const {
    return data_dir_ / "nethub.db";
}

std::filesystem::path Paths::DefaultDownloadsDir() {
    auto downloads = GetKnownFolder(FOLDERID_Downloads, std::filesystem::temp_directory_path());
    return downloads / "NetHub";
}

void Paths::EnsureDirectoriesExist() const {
    std::error_code ec;
    std::filesystem::create_directories(data_dir_, ec);
    std::filesystem::create_directories(LogsDir(), ec);
}

}  // namespace nethub::core
