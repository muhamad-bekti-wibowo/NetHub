#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace nethub::ftp {

struct FsEntry {
    std::string name;
    bool is_directory{false};
    uint64_t size{0};
    int64_t mtime_utc_seconds{0};
};

class VirtualFs {
public:
    explicit VirtualFs(std::filesystem::path root_dir);

    [[nodiscard]] const std::filesystem::path& RootDir() const noexcept { return root_dir_; }

    // Normalizes a virtual FTP path (e.g. "/a/../b" -> "/b") relative to `current_dir`.
    [[nodiscard]] static std::string NormalizeVirtualPath(std::string_view current_dir,
                                                            std::string_view input);

    // Resolves a virtual path to a host filesystem path guaranteed to stay within `root_dir_`.
    [[nodiscard]] std::optional<std::filesystem::path> Resolve(std::string_view current_dir,
                                                               std::string_view input) const;

    [[nodiscard]] std::vector<FsEntry> ListDirectory(const std::filesystem::path& dir) const;
    [[nodiscard]] std::optional<FsEntry> Stat(const std::filesystem::path& target) const;

    [[nodiscard]] static std::string FormatUnixListLine(const FsEntry& entry);
    [[nodiscard]] static std::string FormatMlsdEntry(const FsEntry& entry, bool include_fact_name);
    [[nodiscard]] static std::string FormatMdtmTimestamp(int64_t utc_seconds);

private:
    bool IsInsideRoot(const std::filesystem::path& candidate) const;

    std::filesystem::path root_dir_;
};

}  // namespace nethub::ftp
