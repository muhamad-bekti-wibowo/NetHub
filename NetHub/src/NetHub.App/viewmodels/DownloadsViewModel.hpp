#pragma once

#include "AppController.hpp"

#include <functional>
#include <string>
#include <vector>

namespace nethub::app::vm {

struct DownloadItemVm {
    int64_t id{0};
    std::string filename;
    std::string url;
    std::string category;
    std::string status;
    uint64_t total_bytes{0};
    uint64_t downloaded_bytes{0};
    double progress_percent{0.0};
    double speed_bps{0.0};
    std::string eta_text;
    uint32_t active_segments{0};
    std::vector<nethub::download::Segment> segments;
};

class DownloadsViewModel {
public:
    explicit DownloadsViewModel(AppController& controller);
    ~DownloadsViewModel();

    void SetOnUpdated(std::function<void()> callback);
    void SetCategoryFilter(std::string category);

    [[nodiscard]] std::vector<DownloadItemVm> Items() const;

    int64_t AddDownload(const std::string& url,
                        const std::string& dest_dir,
                        uint32_t segments,
                        bool start_now);
    void Pause(int64_t id);
    void Resume(int64_t id);
    void Remove(int64_t id, bool delete_file);

private:
    static std::string FormatEta(uint64_t remaining_bytes, double speed_bps);

    AppController& controller_;
    std::string category_filter_{"All"};
    uint64_t sub_id_{0};
    std::function<void()> on_updated_;
};

}  // namespace nethub::app::vm
