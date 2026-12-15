#pragma once

#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <string_view>

namespace nethub::core {

enum class LogLevel {
    Debug = 0,
    Info = 1,
    Warn = 2,
    Error = 3,
};

class Logger {
public:
    explicit Logger(std::filesystem::path logs_dir, int retention_days = 30);

    void SetMinLevel(LogLevel level) noexcept { min_level_ = level; }
    [[nodiscard]] LogLevel MinLevel() const noexcept { return min_level_; }

    void Log(LogLevel level, std::string_view component, std::string_view message);

    void Debug(std::string_view component, std::string_view message) {
        Log(LogLevel::Debug, component, message);
    }
    void Info(std::string_view component, std::string_view message) {
        Log(LogLevel::Info, component, message);
    }
    void Warn(std::string_view component, std::string_view message) {
        Log(LogLevel::Warn, component, message);
    }
    void Error(std::string_view component, std::string_view message) {
        Log(LogLevel::Error, component, message);
    }

    void PruneOldLogs();

private:
    void RotateIfNeededLocked(std::string_view date_str);

    std::filesystem::path logs_dir_;
    int retention_days_;
    LogLevel min_level_{LogLevel::Info};
    std::mutex mutex_;
    std::string current_date_;
    std::ofstream stream_;
};

}  // namespace nethub::core
