#include "nethub/ftp/VirtualFs.hpp"
#include "nethub/core/PathUtils.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <ctime>
#include <iomanip>
#include <sstream>
#include <vector>

namespace nethub::ftp {

namespace {

int64_t FileTimeToUnixSeconds(std::filesystem::file_time_type ftime) {
    const auto sys_now = std::chrono::system_clock::now();
    const auto file_now = std::filesystem::file_time_type::clock::now();
    const auto sys_tp = std::chrono::time_point_cast<std::chrono::seconds>(
        ftime - file_now + sys_now);
    return sys_tp.time_since_epoch().count();
}

std::string FormatUnixListTimestamp(int64_t utc_seconds) {
    const std::time_t tt = static_cast<std::time_t>(utc_seconds);
    std::tm tm_val{};
    localtime_s(&tm_val, &tt);

    static constexpr std::array<const char*, 12> kMonths{
        "Jan", "Feb", "Mar", "Apr", "May", "Jun",
        "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};

    const char* month = (tm_val.tm_mon >= 0 && tm_val.tm_mon < 12) ? kMonths[tm_val.tm_mon] : "Jan";
    std::ostringstream oss;
    oss << month << ' '
        << std::setw(2) << std::setfill('0') << tm_val.tm_mday << ' '
        << std::setw(2) << std::setfill('0') << tm_val.tm_hour << ':'
        << std::setw(2) << std::setfill('0') << tm_val.tm_min;
    return oss.str();
}

}  // namespace

VirtualFs::VirtualFs(std::filesystem::path root_dir) {
    std::error_code ec;
    auto canon = std::filesystem::weakly_canonical(root_dir, ec);
    root_dir_ = ec ? root_dir.lexically_normal() : canon;
}

std::string VirtualFs::NormalizeVirtualPath(std::string_view current_dir, std::string_view input) {
    std::string combined;
    if (!input.empty() && (input.front() == '/' || input.front() == '\\')) {
        combined.assign(input);
    } else {
        combined.assign(current_dir.empty() ? "/" : current_dir);
        if (!combined.empty() && combined.back() != '/') {
            combined.push_back('/');
        }
        combined.append(input);
    }

    std::vector<std::string_view> stack;
    size_t i = 0;
    while (i < combined.size()) {
        while (i < combined.size() && (combined[i] == '/' || combined[i] == '\\')) {
            ++i;
        }
        if (i >= combined.size()) break;
        size_t j = i;
        while (j < combined.size() && combined[j] != '/' && combined[j] != '\\') {
            ++j;
        }
        std::string_view seg(combined.data() + i, j - i);
        if (seg == "..") {
            if (!stack.empty()) {
                stack.pop_back();
            }
        } else if (!seg.empty() && seg != ".") {
            stack.push_back(seg);
        }
        i = j;
    }

    if (stack.empty()) {
        return "/";
    }
    std::string out;
    for (const auto seg : stack) {
        out.push_back('/');
        out.append(seg);
    }
    return out;
}

bool VirtualFs::IsInsideRoot(const std::filesystem::path& candidate) const {
    std::error_code ec;
    const auto norm_root = std::filesystem::weakly_canonical(root_dir_, ec);
    const auto& base = ec ? root_dir_ : norm_root;

    std::error_code ec2;
    const auto norm_cand = std::filesystem::weakly_canonical(candidate, ec2);
    const auto& target = ec2 ? candidate.lexically_normal() : norm_cand;

    auto root_it = base.begin();
    auto cand_it = target.begin();
    for (; root_it != base.end(); ++root_it, ++cand_it) {
        if (cand_it == target.end()) {
            return false;
        }
        // Windows filesystem path comparison (case-insensitive)
        std::wstring r = root_it->wstring();
        std::wstring c = cand_it->wstring();
        if (r.empty() && c.empty()) continue;
        if (_wcsicmp(r.c_str(), c.c_str()) != 0) {
            return false;
        }
    }
    return true;
}

std::optional<std::filesystem::path> VirtualFs::Resolve(std::string_view current_dir,
                                                        std::string_view input) const {
    if (input.find('\0') != std::string_view::npos) {
        return std::nullopt;
    }
    const std::string vpath = NormalizeVirtualPath(current_dir, input);
    std::filesystem::path rel;
    if (vpath.size() > 1) {
        rel = nethub::core::Utf8ToPath(vpath.substr(1));
    }
    const std::filesystem::path candidate = (rel.empty() ? root_dir_ : (root_dir_ / rel).lexically_normal());
    if (!IsInsideRoot(candidate)) {
        return std::nullopt;
    }
    return candidate;
}

std::vector<FsEntry> VirtualFs::ListDirectory(const std::filesystem::path& dir) const {
    std::vector<FsEntry> entries;
    std::error_code ec;
    if (!std::filesystem::exists(dir, ec) || !std::filesystem::is_directory(dir, ec)) {
        return entries;
    }

    for (const auto& item : std::filesystem::directory_iterator(dir, ec)) {
        if (ec) break;
        FsEntry e;
        e.name = nethub::core::PathToUtf8(item.path().filename());
        std::error_code ec2;
        e.is_directory = item.is_directory(ec2);
        e.size = e.is_directory ? 4096ULL : item.file_size(ec2);
        if (ec2) e.size = 0;
        const auto mtime = item.last_write_time(ec2);
        e.mtime_utc_seconds = ec2 ? 0 : FileTimeToUnixSeconds(mtime);
        entries.push_back(std::move(e));
    }

    std::sort(entries.begin(), entries.end(), [](const FsEntry& a, const FsEntry& b) {
        if (a.is_directory != b.is_directory) {
            return a.is_directory > b.is_directory;
        }
        return _stricmp(a.name.c_str(), b.name.c_str()) < 0;
    });
    return entries;
}

std::optional<FsEntry> VirtualFs::Stat(const std::filesystem::path& target) const {
    std::error_code ec;
    if (!std::filesystem::exists(target, ec)) {
        return std::nullopt;
    }
    FsEntry e;
    e.name = nethub::core::PathToUtf8(target.filename());
    if (e.name.empty()) {
        e.name = "/";
    }
    e.is_directory = std::filesystem::is_directory(target, ec);
    e.size = e.is_directory ? 0ULL : std::filesystem::file_size(target, ec);
    if (ec) e.size = 0;
    const auto mtime = std::filesystem::last_write_time(target, ec);
    e.mtime_utc_seconds = ec ? 0 : FileTimeToUnixSeconds(mtime);
    return e;
}

std::string VirtualFs::FormatUnixListLine(const FsEntry& entry) {
    std::ostringstream oss;
    oss << (entry.is_directory ? "drwxr-xr-x  2 ftp ftp  " : "-rw-r--r--  1 ftp ftp  ")
        << std::setw(12) << entry.size << ' '
        << FormatUnixListTimestamp(entry.mtime_utc_seconds) << ' '
        << entry.name;
    return oss.str();
}

std::string VirtualFs::FormatMdtmTimestamp(int64_t utc_seconds) {
    const std::time_t tt = static_cast<std::time_t>(utc_seconds);
    std::tm tm_val{};
    gmtime_s(&tm_val, &tt);
    std::ostringstream oss;
    oss << std::setw(4) << std::setfill('0') << (tm_val.tm_year + 1900)
        << std::setw(2) << std::setfill('0') << (tm_val.tm_mon + 1)
        << std::setw(2) << std::setfill('0') << tm_val.tm_mday
        << std::setw(2) << std::setfill('0') << tm_val.tm_hour
        << std::setw(2) << std::setfill('0') << tm_val.tm_min
        << std::setw(2) << std::setfill('0') << tm_val.tm_sec;
    return oss.str();
}

std::string VirtualFs::FormatMlsdEntry(const FsEntry& entry, bool include_fact_name) {
    std::ostringstream oss;
    oss << "type=" << (entry.is_directory ? "dir" : "file") << ';';
    if (!entry.is_directory) {
        oss << "size=" << entry.size << ';';
    }
    oss << "modify=" << FormatMdtmTimestamp(entry.mtime_utc_seconds) << ';';
    if (include_fact_name) {
        oss << ' ' << entry.name;
    }
    return oss.str();
}

}  // namespace nethub::ftp
