#pragma once

#include "nethub/core/Database.hpp"
#include "nethub/core/EventBus.hpp"
#include "nethub/core/Logger.hpp"
#include "nethub/core/Settings.hpp"
#include "nethub/download/RateLimiter.hpp"
#include "nethub/download/ResumeStore.hpp"

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

namespace nethub::download {

struct AddDownloadRequest {
    std::string url;
    std::string dest_dir;
    std::string filename;
    std::string cookies;
    std::string referrer;
    uint32_t segments{0};  // 0 = use settings default
    bool start_immediately{true};
    uint64_t speed_limit_bps{0};
};

struct DownloadView {
    DownloadRecord record;
    double speed_bps{0.0};
    uint32_t active_segments{0};
};

class DownloadManager {
public:
    DownloadManager(nethub::core::Database& db,
                    nethub::core::SettingsStore& settings,
                    nethub::core::EventBus& event_bus,
                    nethub::core::Logger& logger);
    ~DownloadManager();

    DownloadManager(const DownloadManager&) = delete;
    DownloadManager& operator=(const DownloadManager&) = delete;

    void Start();
    void Stop();

    int64_t AddDownload(const AddDownloadRequest& request);
    bool Pause(int64_t download_id);
    bool Resume(int64_t download_id);
    bool Cancel(int64_t download_id);
    bool Remove(int64_t download_id, bool delete_file = false);
    void PauseAll();
    bool MoveInQueue(int64_t download_id, int delta);

    void SetGlobalSpeedLimit(uint64_t bytes_per_sec);
    void SetDownloadSpeedLimit(int64_t download_id, uint64_t bytes_per_sec);

    [[nodiscard]] std::vector<DownloadView> ListDownloads() const;
    [[nodiscard]] std::optional<DownloadView> GetDownload(int64_t download_id) const;

private:
    struct ActiveTaskState;

    void WorkerLoop();
    void ScheduleDownloadsLocked();
    void RunProbeAndTransfer(int64_t download_id);

    nethub::core::Database& db_;
    nethub::core::SettingsStore& settings_;
    nethub::core::EventBus& event_bus_;
    nethub::core::Logger& logger_;
    mutable ResumeStore store_;
    TokenBucketRateLimiter global_limiter_;

    mutable std::mutex mutex_;
    std::condition_variable cv_;
    std::atomic<bool> stop_requested_{false};
    std::thread worker_thread_;

    std::unordered_map<int64_t, std::shared_ptr<ActiveTaskState>> active_tasks_;
    std::unordered_map<int64_t, double> speeds_bps_;
};

}  // namespace nethub::download
