#pragma once

#include <filesystem>
#include <string>
#include <string_view>

namespace nethub::core {

[[nodiscard]] inline std::string PathToUtf8(const std::filesystem::path& p) {
    const auto u8 = p.u8string();
    return std::string(reinterpret_cast<const char*>(u8.data()), u8.size());
}

[[nodiscard]] inline std::filesystem::path Utf8ToPath(std::string_view s) {
    return std::filesystem::path(
        std::u8string_view(reinterpret_cast<const char8_t*>(s.data()), s.size()));
}

}  // namespace nethub::core
