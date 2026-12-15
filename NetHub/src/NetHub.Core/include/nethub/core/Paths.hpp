#pragma once

#include <filesystem>

namespace nethub::core {

class Paths {
public:
    explicit Paths(std::filesystem::path root_override = {});

    [[nodiscard]] const std::filesystem::path& DataDir() const noexcept { return data_dir_; }
    [[nodiscard]] std::filesystem::path LogsDir() const;
    [[nodiscard]] std::filesystem::path SettingsPath() const;
    [[nodiscard]] std::filesystem::path DatabasePath() const;
    [[nodiscard]] static std::filesystem::path DefaultDownloadsDir();

    void EnsureDirectoriesExist() const;

private:
    std::filesystem::path data_dir_;
};

}  // namespace nethub::core
