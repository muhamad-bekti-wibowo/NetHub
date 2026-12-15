#include "nethub/core/Logger.hpp"

#include <chrono>
#include <ctime>
#include <iomanip>
#include <sstream>

namespace nethub::core {

namespace {

std::tm ToLocalTm(std::time_t t) {
    std::tm tm_buf{};
    localtime_s(&tm_buf, &t);
    return tm_buf;
}

std::string FormatDate(const std::tm& tm_val) {
    std::ostringstream oss;
    oss << std::put_time(&tm_val, "%Y-%m-%d");
    return oss.str();
}

std::string FormatTimestamp(const std::tm& tm_val) {
    std::ostringstream oss;
    oss << std::put_time(&tm_val, "%Y-%m-%d %H:%M:%S");
    return oss.str();
}

std::string_view LevelTag(LogLevel level) noexcept {
    switch (level) {
        case LogLevel::Debug:
            return "DEBUG";
        case LogLevel::Info:
            return "INFO";
        case LogLevel::Warn:
            return "WARN";
        case LogLevel::Error:
            return "ERROR";
    }
    return "INFO";
}

}  // namespace

Logger::Logger(std::filesystem::path logs_dir, int retention_days)
    : logs_dir_(std::move(logs_dir)), retention_days_(retention_days) {
    std::error_code ec;
    std::filesystem::create_directories(logs_dir_, ec);
    PruneOldLogs();
}

void Logger::Log(LogLevel level, std::string_view component, std::string_view message) {
    if (static_cast<int>(level) < static_cast<int>(min_level_)) {
        return;
    }

    const auto now = std::chrono::system_clock::now();
    const auto now_t = std::chrono::system_clock::to_time_t(now);
    const std::tm tm_val = ToLocalTm(now_t);
    const std::string date_str = FormatDate(tm_val);
    const std::string ts_str = FormatTimestamp(tm_val);

    std::scoped_lock lock(mutex_);
    RotateIfNeededLocked(date_str);
    if (stream_.is_open()) {
        stream_ << '[' << ts_str << "] [" << LevelTag(level) << "] [" << component << "] "
                << message << '\n';
        stream_.flush();
    }
}

void Logger::RotateIfNeededLocked(std::string_view date_str) {
    if (current_date_ == date_str && stream_.is_open()) {
        return;
    }
    if (stream_.is_open()) {
        stream_.close();
    }
    current_date_ = std::string(date_str);
    const auto file_path = logs_dir_ / ("nethub-" + current_date_ + ".log");
    stream_.open(file_path, std::ios::app | std::ios::out);
}

void Logger::PruneOldLogs() {
    if (retention_days_ <= 0) {
        return;
    }
    std::error_code ec;
    if (!std::filesystem::exists(logs_dir_, ec)) {
        return;
    }

    const auto cutoff =
        std::filesystem::file_time_type::clock::now() - std::chrono::hours(24LL * retention_days_);

    for (const auto& entry : std::filesystem::directory_iterator(logs_dir_, ec)) {
        if (!entry.is_regular_file(ec)) {
            continue;
        }
        if (entry.path().extension() != ".log") {
            continue;
        }
        const auto mtime = entry.last_write_time(ec);
        if (!ec && mtime < cutoff) {
            std::filesystem::remove(entry.path(), ec);
        }
    }
}

}  // namespace nethub::core
