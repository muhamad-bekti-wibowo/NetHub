#include "nethub/download/Categorizer.hpp"
#include "nethub/core/PathUtils.hpp"

#include <algorithm>
#include <array>
#include <cctype>

namespace nethub::download {

namespace {

std::string ToLowerAscii(std::string_view s) {
    std::string out;
    out.reserve(s.size());
    for (unsigned char ch : s) {
        out.push_back(static_cast<char>(std::tolower(ch)));
    }
    return out;
}

template <size_t N>
bool Contains(const std::array<std::string_view, N>& list, std::string_view ext) {
    return std::find(list.begin(), list.end(), ext) != list.end();
}

constexpr std::array<std::string_view, 10> kVideoExts{
    "mp4", "mkv", "avi", "mov", "wmv", "flv", "webm", "m4v", "ts", "mpg"};
constexpr std::array<std::string_view, 8> kMusicExts{
    "mp3", "flac", "wav", "aac", "ogg", "m4a", "wma", "opus"};
constexpr std::array<std::string_view, 7> kProgramExts{
    "exe", "msi", "msix", "bat", "cmd", "ps1", "appx"};
constexpr std::array<std::string_view, 10> kDocExts{
    "pdf", "doc", "docx", "xls", "xlsx", "ppt", "pptx", "txt", "md", "csv"};
constexpr std::array<std::string_view, 8> kArchiveExts{
    "zip", "rar", "7z", "tar", "gz", "bz2", "xz", "iso"};

}  // namespace

FileCategory Categorizer::Classify(std::string_view filename) {
    const auto dot = filename.rfind('.');
    if (dot == std::string_view::npos || dot + 1 >= filename.size()) {
        return FileCategory::Other;
    }
    const std::string ext = ToLowerAscii(filename.substr(dot + 1));
    if (Contains(kVideoExts, ext)) return FileCategory::Video;
    if (Contains(kMusicExts, ext)) return FileCategory::Music;
    if (Contains(kProgramExts, ext)) return FileCategory::Programs;
    if (Contains(kDocExts, ext)) return FileCategory::Documents;
    if (Contains(kArchiveExts, ext)) return FileCategory::Compressed;
    return FileCategory::Other;
}

std::string_view Categorizer::CategoryName(FileCategory category) noexcept {
    switch (category) {
        case FileCategory::Video:
            return "Video";
        case FileCategory::Music:
            return "Music";
        case FileCategory::Programs:
            return "Programs";
        case FileCategory::Documents:
            return "Documents";
        case FileCategory::Compressed:
            return "Compressed";
        case FileCategory::Other:
            return "Other";
    }
    return "Other";
}

std::filesystem::path Categorizer::ResolveDestinationDir(
    const std::filesystem::path& base_dir,
    std::string_view filename,
    bool categorize_enabled,
    const std::unordered_map<std::string, std::string>& folder_map) {
    if (!categorize_enabled) {
        return base_dir;
    }
    const std::string cat(CategoryName(Classify(filename)));
    if (cat == "Other") {
        return base_dir;
    }
    auto it = folder_map.find(cat);
    const std::string subfolder = (it != folder_map.end() && !it->second.empty()) ? it->second : cat;
    return base_dir / nethub::core::Utf8ToPath(subfolder);
}

}  // namespace nethub::download
