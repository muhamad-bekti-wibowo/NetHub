#pragma once

#include <filesystem>
#include <string>
#include <string_view>
#include <unordered_map>

namespace nethub::download {

enum class FileCategory {
    Video,
    Music,
    Programs,
    Documents,
    Compressed,
    Other,
};

class Categorizer {
public:
    [[nodiscard]] static FileCategory Classify(std::string_view filename);
    [[nodiscard]] static std::string_view CategoryName(FileCategory category) noexcept;
    [[nodiscard]] static std::filesystem::path ResolveDestinationDir(
        const std::filesystem::path& base_dir,
        std::string_view filename,
        bool categorize_enabled,
        const std::unordered_map<std::string, std::string>& folder_map);
};

}  // namespace nethub::download
