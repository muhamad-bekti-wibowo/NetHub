#pragma once

#include "nethub/core/Database.hpp"
#include "nethub/download/Segment.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace nethub::download {

enum class DownloadStatus {
    Queued,
    Probing,
    Downloading,
    Paused,
    Completed,
    Failed,
    Cancelled,
};

[[nodiscard]] std::string_view ToString(DownloadStatus status) noexcept;
[[nodiscard]] DownloadStatus DownloadStatusFromString(std::string_view s) noexcept;

struct DownloadRecord {
    int64_t id{0};
    std::string url;
    std::string dest_path;
    std::string filename;
    std::string category{"Other"};
    DownloadStatus status{DownloadStatus::Queued};
    uint64_t total_bytes{0};
    uint64_t downloaded_bytes{0};
    uint32_t segment_count{8};
    bool supports_range{false};
    std::string etag;
    std::string last_modified;
    std::string cookies;
    std::string referrer;
    int64_t queue_order{0};
    uint64_t speed_limit_bps{0};
    std::string error_message;
    int64_t created_at{0};
    int64_t updated_at{0};
    std::vector<Segment> segments;
};

class ResumeStore {
public:
    explicit ResumeStore(nethub::core::Database& db);

    int64_t InsertDownload(DownloadRecord& record);
    void UpdateDownload(const DownloadRecord& record);
    void SaveSegments(int64_t download_id, const std::vector<Segment>& segments);
    void UpdateSegmentProgress(int64_t download_id, const Segment& segment);
    void DeleteDownload(int64_t download_id);
    void UpdateQueueOrder(int64_t download_id, int64_t queue_order);

    [[nodiscard]] std::optional<DownloadRecord> GetDownload(int64_t download_id);
    [[nodiscard]] std::vector<DownloadRecord> ListDownloads();

private:
    std::vector<Segment> LoadSegments(int64_t download_id);
    nethub::core::Database& db_;
};

}  // namespace nethub::download
