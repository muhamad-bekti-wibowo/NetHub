#include "DownloadsViewModel.hpp"

#include <sstream>

namespace nethub::app::vm {

DownloadsViewModel::DownloadsViewModel(AppController& controller) : controller_(controller) {
    sub_id_ = controller_.EventBus().Subscribe([this](const nethub::core::NetHubEvent& ev) {
        if (std::holds_alternative<nethub::core::DownloadProgressEvent>(ev) ||
            std::holds_alternative<nethub::core::DownloadStatusChangedEvent>(ev)) {
            if (on_updated_) on_updated_();
        }
    });
}

DownloadsViewModel::~DownloadsViewModel() {
    controller_.EventBus().Unsubscribe(sub_id_);
}

void DownloadsViewModel::SetOnUpdated(std::function<void()> callback) {
    on_updated_ = std::move(callback);
}

void DownloadsViewModel::SetCategoryFilter(std::string category) {
    category_filter_ = std::move(category);
}

std::vector<DownloadItemVm> DownloadsViewModel::Items() const {
    const auto views = controller_.Downloads().ListDownloads();
    std::vector<DownloadItemVm> items;
    items.reserve(views.size());

    for (const auto& v : views) {
        if (category_filter_ != "All" && v.record.category != category_filter_) {
            continue;
        }
        DownloadItemVm item;
        item.id = v.record.id;
        item.filename = v.record.filename;
        item.url = v.record.url;
        item.category = v.record.category;
        item.status = std::string(nethub::download::ToString(v.record.status));
        item.total_bytes = v.record.total_bytes;
        item.downloaded_bytes = v.record.downloaded_bytes;
        item.progress_percent =
            v.record.total_bytes > 0
                ? (100.0 * static_cast<double>(v.record.downloaded_bytes) /
                   static_cast<double>(v.record.total_bytes))
                : 0.0;
        item.speed_bps = v.speed_bps;
        const uint64_t rem =
            v.record.total_bytes > v.record.downloaded_bytes
                ? (v.record.total_bytes - v.record.downloaded_bytes)
                : 0;
        item.eta_text = FormatEta(rem, v.speed_bps);
        item.active_segments = v.active_segments;
        item.segments = v.record.segments;
        items.push_back(std::move(item));
    }
    return items;
}

int64_t DownloadsViewModel::AddDownload(const std::string& url,
                                        const std::string& dest_dir,
                                        uint32_t segments,
                                        bool start_now) {
    nethub::download::AddDownloadRequest req;
    req.url = url;
    req.dest_dir = dest_dir;
    req.segments = segments;
    req.start_immediately = start_now;
    return controller_.Downloads().AddDownload(req);
}

void DownloadsViewModel::Pause(int64_t id) {
    controller_.Downloads().Pause(id);
}

void DownloadsViewModel::Resume(int64_t id) {
    controller_.Downloads().Resume(id);
}

void DownloadsViewModel::Remove(int64_t id, bool delete_file) {
    controller_.Downloads().Remove(id, delete_file);
}

std::string DownloadsViewModel::FormatEta(uint64_t remaining_bytes, double speed_bps) {
    if (remaining_bytes == 0 || speed_bps <= 1.0) {
        return "--";
    }
    const uint64_t secs = static_cast<uint64_t>(static_cast<double>(remaining_bytes) / speed_bps);
    const uint64_t h = secs / 3600;
    const uint64_t m = (secs % 3600) / 60;
    const uint64_t s = secs % 60;
    std::ostringstream oss;
    if (h > 0) oss << h << "j ";
    if (m > 0 || h > 0) oss << m << "m ";
    oss << s << "d";
    return oss.str();
}

}  // namespace nethub::app::vm
