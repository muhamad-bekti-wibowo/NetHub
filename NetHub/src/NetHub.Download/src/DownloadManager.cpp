#include "nethub/download/DownloadManager.hpp"
#include "nethub/core/PathUtils.hpp"
#include "nethub/download/Categorizer.hpp"
#include "nethub/download/FileWriter.hpp"

#include <curl/curl.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cctype>
#include <cstring>
#include <filesystem>
#include <optional>
#include <sstream>

namespace nethub::download {

namespace {

struct CurlGlobalInit {
    CurlGlobalInit() { curl_global_init(CURL_GLOBAL_DEFAULT); }
    ~CurlGlobalInit() { curl_global_cleanup(); }
};

void EnsureCurlInitialized() {
    static CurlGlobalInit instance;
    (void)instance;
}

struct CurlEasyDeleter {
    void operator()(CURL* h) const noexcept {
        if (h) curl_easy_cleanup(h);
    }
};

struct CurlMultiDeleter {
    void operator()(CURLM* h) const noexcept {
        if (h) curl_multi_cleanup(h);
    }
};

using UniqueCurl = std::unique_ptr<CURL, CurlEasyDeleter>;
using UniqueCurlM = std::unique_ptr<CURLM, CurlMultiDeleter>;

std::string ToLowerAscii(std::string_view s) {
    std::string out;
    out.reserve(s.size());
    for (unsigned char c : s) {
        out.push_back(static_cast<char>(std::tolower(c)));
    }
    return out;
}

std::string Trim(std::string_view s) {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t' || s.front() == '\r' || s.front() == '\n')) {
        s.remove_prefix(1);
    }
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r' || s.back() == '\n')) {
        s.remove_suffix(1);
    }
    return std::string(s);
}

std::string ExtractFilenameFromUrl(std::string_view url) {
    auto q = url.find_first_of("?#");
    auto clean = (q == std::string_view::npos) ? url : url.substr(0, q);
    while (!clean.empty() && clean.back() == '/') {
        clean.remove_suffix(1);
    }
    auto slash = clean.rfind('/');
    if (slash == std::string_view::npos || slash + 1 >= clean.size()) {
        return "download.bin";
    }
    std::string name(clean.substr(slash + 1));
    if (name.empty() || name.find(':') != std::string::npos) {
        return "download.bin";
    }
    return name;
}

std::string SanitizeFilename(std::string name) {
    while (!name.empty() && (name.back() == '.' || name.back() == ' ')) {
        name.pop_back();  // also rejects "." and ".."
    }
    if (name.empty()) {
        return "download.bin";
    }
    for (char& ch : name) {
        switch (ch) {
            case '<':
            case '>':
            case ':':
            case '"':
            case '/':
            case '\\':
            case '|':
            case '?':
            case '*':
                ch = '_';
                break;
            default:
                if (static_cast<unsigned char>(ch) < 32) {
                    ch = '_';
                }
                break;
        }
    }
    return name;
}

// Returns `wanted`, or "name (N).ext" when a file, a .part file or another record already uses it.
std::filesystem::path MakeUniquePath(const std::filesystem::path& wanted,
                                     const std::vector<DownloadRecord>& records,
                                     int64_t own_id) {
    auto taken = [&](const std::filesystem::path& candidate) {
        std::error_code ec;
        auto part = candidate;
        part += L".part";
        if (std::filesystem::exists(candidate, ec) || std::filesystem::exists(part, ec)) {
            return true;
        }
        for (const auto& rec : records) {
            if (rec.id != own_id &&
                _wcsicmp(nethub::core::Utf8ToPath(rec.dest_path).c_str(), candidate.c_str()) == 0) {
                return true;
            }
        }
        return false;
    };
    std::filesystem::path result = wanted;
    for (int n = 1; taken(result); ++n) {
        result = wanted.parent_path() / wanted.stem();
        result += L" (" + std::to_wstring(n) + L")";
        result += wanted.extension();
    }
    return result;
}

struct ProbeResult {
    bool ok{false};
    long http_code{0};
    uint64_t total_bytes{0};
    bool known_size{false};
    bool supports_range{false};
    std::string etag;
    std::string last_modified;
    std::string suggested_filename;
    std::string error;
};

struct ProbeHeaderState {
    std::string accept_ranges;
    std::string content_range;
    std::string content_length;
    std::string etag;
    std::string last_modified;
    std::string content_disposition;
};

size_t ProbeHeaderCallback(char* buffer, size_t size, size_t nitems, void* userdata) {
    const size_t total = size * nitems;
    auto* state = static_cast<ProbeHeaderState*>(userdata);
    std::string_view line(buffer, total);
    auto colon = line.find(':');
    if (colon != std::string_view::npos) {
        const std::string key = ToLowerAscii(Trim(line.substr(0, colon)));
        const std::string val = Trim(line.substr(colon + 1));
        if (key == "accept-ranges") state->accept_ranges = ToLowerAscii(val);
        else if (key == "content-range") state->content_range = val;
        else if (key == "content-length") state->content_length = val;
        else if (key == "etag") state->etag = val;
        else if (key == "last-modified") state->last_modified = val;
        else if (key == "content-disposition") state->content_disposition = val;
    }
    return total;
}

size_t ProbeWriteDiscard(char*, size_t size, size_t nitems, void*) {
    // Abort body immediately after 1-byte range probe headers arrive
    return size * nitems;
}

std::string ParseContentDispositionFilename(std::string_view cd) {
    const std::string lower = ToLowerAscii(cd);
    auto pos = lower.find("filename=");
    if (pos == std::string::npos) {
        return {};
    }
    std::string_view val = cd.substr(pos + 9);
    if (!val.empty() && val.front() == '"') {
        val.remove_prefix(1);
        auto endq = val.find('"');
        if (endq != std::string_view::npos) {
            return std::string(val.substr(0, endq));
        }
    }
    auto semi = val.find(';');
    if (semi != std::string_view::npos) {
        val = val.substr(0, semi);
    }
    return Trim(val);
}

ProbeResult ProbeUrl(const std::string& url,
                     const std::string& cookies,
                     const std::string& referrer) {
    EnsureCurlInitialized();
    ProbeResult res;
    UniqueCurl curl(curl_easy_init());
    if (!curl) {
        res.error = "Failed to initialize curl";
        return res;
    }

    ProbeHeaderState headers;
    curl_easy_setopt(curl.get(), CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl.get(), CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl.get(), CURLOPT_MAXREDIRS, 10L);
    curl_easy_setopt(curl.get(), CURLOPT_RANGE, "0-0");
    curl_easy_setopt(curl.get(), CURLOPT_HEADERFUNCTION, ProbeHeaderCallback);
    curl_easy_setopt(curl.get(), CURLOPT_HEADERDATA, &headers);
    curl_easy_setopt(curl.get(), CURLOPT_WRITEFUNCTION, ProbeWriteDiscard);
    curl_easy_setopt(curl.get(), CURLOPT_CONNECTTIMEOUT, 15L);
    curl_easy_setopt(curl.get(), CURLOPT_TIMEOUT, 20L);
    curl_easy_setopt(curl.get(), CURLOPT_SSL_VERIFYPEER, 1L);
    curl_easy_setopt(curl.get(), CURLOPT_USERAGENT, "NetHub/1.0");
    if (!cookies.empty()) {
        curl_easy_setopt(curl.get(), CURLOPT_COOKIE, cookies.c_str());
    }
    if (!referrer.empty()) {
        curl_easy_setopt(curl.get(), CURLOPT_REFERER, referrer.c_str());
    }

    const CURLcode code = curl_easy_perform(curl.get());
    curl_easy_getinfo(curl.get(), CURLINFO_RESPONSE_CODE, &res.http_code);

    if (code != CURLE_OK) {
        res.error = curl_easy_strerror(code);
        return res;
    }

    if (res.http_code >= 400 && res.http_code != 416) {
        res.error = "HTTP " + std::to_string(res.http_code);
        return res;
    }

    res.ok = true;
    res.etag = headers.etag;
    res.last_modified = headers.last_modified;
    res.suggested_filename = ParseContentDispositionFilename(headers.content_disposition);

    if (res.http_code == 206) {
        res.supports_range = true;
        auto slash = headers.content_range.rfind('/');
        if (slash != std::string::npos) {
            std::string total_str = Trim(std::string_view(headers.content_range).substr(slash + 1));
            if (total_str != "*" && !total_str.empty()) {
                try {
                    res.total_bytes = std::stoull(total_str);
                    res.known_size = true;
                } catch (...) {
                }
            }
        }
    } else if (res.http_code == 416) {
        res.supports_range = true;
        res.total_bytes = 0;
        res.known_size = true;
    } else {
        res.supports_range = (headers.accept_ranges.find("bytes") != std::string::npos);
        if (!headers.content_length.empty()) {
            try {
                res.total_bytes = std::stoull(headers.content_length);
                res.known_size = true;
            } catch (...) {
            }
        }
    }

    return res;
}

}  // namespace

struct SegmentTransfer {
    int64_t download_id{0};
    uint32_t segment_index{0};
    CURL* easy{nullptr};
    std::vector<std::byte> buffer;
    bool paused_for_rate{false};
    bool response_checked{false};
    long http_code{0};
    std::chrono::steady_clock::time_point retry_at{};
    bool waiting_retry{false};
};

struct DownloadManager::ActiveTaskState {
    DownloadRecord record;
    FileWriter writer;
    TokenBucketRateLimiter limiter;
    std::vector<std::unique_ptr<SegmentTransfer>> transfers;
    bool pause_requested{false};
    bool cancel_requested{false};
    bool remove_requested{false};
    bool delete_file_on_remove{false};
    uint64_t bytes_since_last_tick{0};
    double current_speed_bps{0.0};
    std::chrono::steady_clock::time_point last_tick{std::chrono::steady_clock::now()};
    std::chrono::steady_clock::time_point last_db_flush{std::chrono::steady_clock::now()};
};

DownloadManager::DownloadManager(nethub::core::Database& db,
                                 nethub::core::SettingsStore& settings,
                                 nethub::core::EventBus& event_bus,
                                 nethub::core::Logger& logger)
    : db_(db),
      settings_(settings),
      event_bus_(event_bus),
      logger_(logger),
      store_(db_),
      global_limiter_(settings.Get().global_speed_limit_bps) {
    EnsureCurlInitialized();
}

DownloadManager::~DownloadManager() {
    Stop();
}

void DownloadManager::Start() {
    if (worker_thread_.joinable()) {
        return;
    }
    stop_requested_ = false;
    {
        // Anything still marked as running was interrupted by a crash or power loss.
        std::scoped_lock lock(mutex_);
        for (auto& rec : store_.ListDownloads()) {
            if (rec.status == DownloadStatus::Downloading || rec.status == DownloadStatus::Probing) {
                rec.status = DownloadStatus::Queued;
                store_.UpdateDownload(rec);
            }
        }
    }
    worker_thread_ = std::thread(&DownloadManager::WorkerLoop, this);
}

void DownloadManager::Stop() {
    stop_requested_ = true;
    cv_.notify_all();
    if (worker_thread_.joinable()) {
        worker_thread_.join();
    }
}

int64_t DownloadManager::AddDownload(const AddDownloadRequest& request) {
    const auto cfg = settings_.Get();

    std::string fname = request.filename.empty()
                            ? ExtractFilenameFromUrl(request.url)
                            : nethub::core::PathToUtf8(
                                  nethub::core::Utf8ToPath(request.filename).filename());
    fname = SanitizeFilename(fname);

    const std::filesystem::path base_dir =
        request.dest_dir.empty() ? nethub::core::Utf8ToPath(cfg.download_dir)
                                 : nethub::core::Utf8ToPath(request.dest_dir);

    const std::filesystem::path resolved_dir = Categorizer::ResolveDestinationDir(
        base_dir, fname, cfg.categorize_downloads && request.dest_dir.empty(), cfg.category_folders);

    DownloadRecord rec;
    rec.url = request.url;
    rec.filename = fname;
    rec.category = std::string(Categorizer::CategoryName(Categorizer::Classify(fname)));
    rec.dest_path = nethub::core::PathToUtf8(resolved_dir / nethub::core::Utf8ToPath(fname));
    rec.status = request.start_immediately ? DownloadStatus::Queued : DownloadStatus::Paused;
    rec.segment_count = request.segments > 0 ? request.segments : cfg.default_segments;
    rec.cookies = request.cookies;
    rec.referrer = request.referrer;
    rec.speed_limit_bps =
        request.speed_limit_bps > 0 ? request.speed_limit_bps : cfg.per_download_speed_limit_bps;

    int64_t id = 0;
    {
        std::scoped_lock lock(mutex_);
        const auto unique = MakeUniquePath(nethub::core::Utf8ToPath(rec.dest_path),
                                           store_.ListDownloads(), 0);
        rec.dest_path = nethub::core::PathToUtf8(unique);
        rec.filename = nethub::core::PathToUtf8(unique.filename());
        id = store_.InsertDownload(rec);
    }

    event_bus_.Publish(nethub::core::DownloadStatusChangedEvent{
        id, std::string(ToString(rec.status)), "Added to queue"});
    logger_.Info("Download", "Added download #" + std::to_string(id) + ": " + rec.url);

    cv_.notify_all();
    return id;
}

bool DownloadManager::Pause(int64_t download_id) {
    bool updated = false;
    {
        std::scoped_lock lock(mutex_);
        if (auto it = active_tasks_.find(download_id); it != active_tasks_.end()) {
            it->second->pause_requested = true;
            updated = true;
        } else if (auto rec = store_.GetDownload(download_id)) {
            if (rec->status == DownloadStatus::Queued || rec->status == DownloadStatus::Probing ||
                rec->status == DownloadStatus::Downloading) {
                rec->status = DownloadStatus::Paused;
                store_.UpdateDownload(*rec);
                updated = true;
            }
        }
    }
    if (updated) {
        cv_.notify_all();
    }
    return updated;
}

bool DownloadManager::Resume(int64_t download_id) {
    bool updated = false;
    {
        std::scoped_lock lock(mutex_);
        if (auto rec = store_.GetDownload(download_id)) {
            if (rec->status == DownloadStatus::Paused || rec->status == DownloadStatus::Failed) {
                rec->status = DownloadStatus::Queued;
                rec->error_message.clear();
                store_.UpdateDownload(*rec);
                updated = true;
            }
        }
    }
    if (updated) {
        event_bus_.Publish(nethub::core::DownloadStatusChangedEvent{
            download_id, "Queued", "Resumed"});
        cv_.notify_all();
    }
    return updated;
}

bool DownloadManager::Cancel(int64_t download_id) {
    bool updated = false;
    {
        std::scoped_lock lock(mutex_);
        if (auto it = active_tasks_.find(download_id); it != active_tasks_.end()) {
            it->second->cancel_requested = true;
            updated = true;
        } else if (auto rec = store_.GetDownload(download_id)) {
            rec->status = DownloadStatus::Cancelled;
            store_.UpdateDownload(*rec);
            std::error_code ec;
            std::filesystem::remove(nethub::core::Utf8ToPath(rec->dest_path + ".part"), ec);
            updated = true;
        }
    }
    if (updated) {
        cv_.notify_all();
    }
    return updated;
}

bool DownloadManager::Remove(int64_t download_id, bool delete_file) {
    {
        std::scoped_lock lock(mutex_);
        speeds_bps_.erase(download_id);
        if (auto it = active_tasks_.find(download_id); it != active_tasks_.end()) {
            // The worker owns the open file and the record, so it finishes the removal.
            it->second->delete_file_on_remove = delete_file;
            it->second->remove_requested = true;
            it->second->cancel_requested = true;
        } else if (auto rec = store_.GetDownload(download_id)) {
            std::error_code ec;
            std::filesystem::remove(nethub::core::Utf8ToPath(rec->dest_path + ".part"), ec);
            if (delete_file && rec->status == DownloadStatus::Completed) {
                std::filesystem::remove(nethub::core::Utf8ToPath(rec->dest_path), ec);
            }
            store_.DeleteDownload(download_id);
        }
    }
    cv_.notify_all();
    return true;
}

void DownloadManager::PauseAll() {
    std::scoped_lock lock(mutex_);
    for (auto& [id, task] : active_tasks_) {
        task->pause_requested = true;
    }
    for (auto& rec : store_.ListDownloads()) {
        if (rec.status == DownloadStatus::Queued) {
            rec.status = DownloadStatus::Paused;
            store_.UpdateDownload(rec);
        }
    }
    cv_.notify_all();
}

bool DownloadManager::MoveInQueue(int64_t download_id, int delta) {
    std::scoped_lock lock(mutex_);
    auto list = store_.ListDownloads();
    size_t idx = list.size();
    for (size_t i = 0; i < list.size(); ++i) {
        if (list[i].id == download_id) {
            idx = i;
            break;
        }
    }
    if (idx == list.size()) {
        return false;
    }
    const int64_t target_idx = static_cast<int64_t>(idx) + delta;
    if (target_idx < 0 || target_idx >= static_cast<int64_t>(list.size())) {
        return false;
    }
    auto& a = list[idx];
    auto& b = list[static_cast<size_t>(target_idx)];
    std::swap(a.queue_order, b.queue_order);
    store_.UpdateQueueOrder(a.id, a.queue_order);
    store_.UpdateQueueOrder(b.id, b.queue_order);
    return true;
}

void DownloadManager::SetGlobalSpeedLimit(uint64_t bytes_per_sec) {
    global_limiter_.SetLimitBytesPerSec(bytes_per_sec);
}

void DownloadManager::SetDownloadSpeedLimit(int64_t download_id, uint64_t bytes_per_sec) {
    std::scoped_lock lock(mutex_);
    if (auto it = active_tasks_.find(download_id); it != active_tasks_.end()) {
        it->second->limiter.SetLimitBytesPerSec(bytes_per_sec);
    }
    if (auto rec = store_.GetDownload(download_id)) {
        rec->speed_limit_bps = bytes_per_sec;
        store_.UpdateDownload(*rec);
    }
}

std::vector<DownloadView> DownloadManager::ListDownloads() const {
    std::scoped_lock lock(mutex_);
    auto records = store_.ListDownloads();
    std::vector<DownloadView> views;
    views.reserve(records.size());
    for (auto& rec : records) {
        DownloadView view;
        if (auto it = active_tasks_.find(rec.id); it != active_tasks_.end()) {
            if (it->second->remove_requested) {
                continue;
            }
            view.record = it->second->record;
            view.speed_bps = it->second->current_speed_bps;
            for (const auto& s : view.record.segments) {
                if (s.state == SegmentState::Running) {
                    ++view.active_segments;
                }
            }
        } else {
            view.record = std::move(rec);
        }
        views.push_back(std::move(view));
    }
    return views;
}

std::optional<DownloadView> DownloadManager::GetDownload(int64_t download_id) const {
    std::scoped_lock lock(mutex_);
    if (auto it = active_tasks_.find(download_id); it != active_tasks_.end()) {
        DownloadView view;
        view.record = it->second->record;
        view.speed_bps = it->second->current_speed_bps;
        for (const auto& s : view.record.segments) {
            if (s.state == SegmentState::Running) {
                ++view.active_segments;
            }
        }
        return view;
    }
    if (auto rec = store_.GetDownload(download_id)) {
        DownloadView view;
        view.record = std::move(*rec);
        return view;
    }
    return std::nullopt;
}

void DownloadManager::WorkerLoop() {
    UniqueCurlM multi(curl_multi_init());
    if (!multi) {
        logger_.Error("Download", "Failed to initialize curl_multi handle");
        return;
    }

    struct WriteCtx {
        DownloadManager* manager{nullptr};
        ActiveTaskState* task{nullptr};
        SegmentTransfer* transfer{nullptr};
    };

    std::unordered_map<CURL*, std::unique_ptr<WriteCtx>> contexts;

    auto flush_transfer_buffer = [](ActiveTaskState& task, SegmentTransfer& xfer) -> bool {
        if (xfer.buffer.empty()) {
            return true;
        }
        Segment* seg = nullptr;
        for (auto& s : task.record.segments) {
            if (s.index == xfer.segment_index) {
                seg = &s;
                break;
            }
        }
        if (!seg) {
            xfer.buffer.clear();
            return false;
        }
        const uint64_t write_offset = seg->current_offset;
        if (!task.writer.WriteAt(write_offset, xfer.buffer)) {
            return false;
        }
        seg->current_offset += xfer.buffer.size();
        task.record.downloaded_bytes += xfer.buffer.size();
        task.bytes_since_last_tick += xfer.buffer.size();
        xfer.buffer.clear();
        return true;
    };

    auto write_cb = [](char* ptr, size_t size, size_t nmemb, void* userdata) -> size_t {
        const size_t bytes = size * nmemb;
        if (bytes == 0) return 0;

        auto* ctx = static_cast<WriteCtx*>(userdata);
        auto* task = ctx->task;
        auto* xfer = ctx->transfer;

        if (task->pause_requested || task->cancel_requested || ctx->manager->stop_requested_) {
            return 0;
        }

        const bool ranged = task->record.supports_range && task->record.total_bytes > 0;
        if (!xfer->response_checked) {
            curl_easy_getinfo(xfer->easy, CURLINFO_RESPONSE_CODE, &xfer->http_code);
            // A ranged request answered with 200 would write the wrong bytes at this offset.
            if (ranged ? xfer->http_code != 206 : (xfer->http_code < 200 || xfer->http_code >= 300)) {
                return 0;
            }
            xfer->response_checked = true;
        }

        Segment* seg = nullptr;
        for (auto& s : task->record.segments) {
            if (s.index == xfer->segment_index) {
                seg = &s;
                break;
            }
        }
        if (!seg) {
            return 0;
        }

        const uint64_t buffered_end = seg->current_offset + xfer->buffer.size();
        size_t accept = bytes;
        if (ranged) {
            if (buffered_end > seg->end_offset) {
                return 0;
            }
            const uint64_t allowed_remaining = (seg->end_offset - buffered_end) + 1;
            accept = static_cast<size_t>(std::min<uint64_t>(bytes, allowed_remaining));
        }

        auto& global = ctx->manager->global_limiter_;
        if (!global.Ready() || !task->limiter.Ready()) {
            xfer->paused_for_rate = true;
            return CURL_WRITEFUNC_PAUSE;
        }
        global.Charge(accept);
        task->limiter.Charge(accept);

        const auto* raw = reinterpret_cast<const std::byte*>(ptr);
        xfer->buffer.insert(xfer->buffer.end(), raw, raw + accept);

        if (xfer->buffer.size() >= SegmentScheduler::kDefaultBufferBytes) {
            const uint64_t write_offset = seg->current_offset;
            if (!task->writer.WriteAt(write_offset, xfer->buffer)) {
                return 0;
            }
            seg->current_offset += xfer->buffer.size();
            task->record.downloaded_bytes += xfer->buffer.size();
            task->bytes_since_last_tick += xfer->buffer.size();
            xfer->buffer.clear();
        }

        if (accept < bytes) {
            return 0;  // the rest now belongs to another segment
        }
        return bytes;
    };

    auto find_segment = [](ActiveTaskState& task, uint32_t index) -> Segment* {
        for (auto& s : task.record.segments) {
            if (s.index == index) return &s;
        }
        return nullptr;
    };

    auto attach_segment = [&](ActiveTaskState& task, uint32_t index) {
        Segment* found = find_segment(task, index);
        if (!found) return;
        Segment& seg = *found;
        if (!task.record.supports_range || task.record.total_bytes == 0) {
            // Without Range support the server restarts from byte 0.
            seg.current_offset = seg.start_offset;
            task.record.downloaded_bytes = 0;
        }
        auto xfer = std::make_unique<SegmentTransfer>();
        xfer->download_id = task.record.id;
        xfer->segment_index = seg.index;
        xfer->buffer.reserve(SegmentScheduler::kDefaultBufferBytes);

        CURL* eh = curl_easy_init();
        if (!eh) {
            return;
        }
        xfer->easy = eh;

        auto ctx = std::make_unique<WriteCtx>();
        ctx->manager = this;
        ctx->task = &task;
        ctx->transfer = xfer.get();

        curl_easy_setopt(eh, CURLOPT_URL, task.record.url.c_str());
        curl_easy_setopt(eh, CURLOPT_FOLLOWLOCATION, 1L);
        curl_easy_setopt(eh, CURLOPT_FAILONERROR, 1L);
        curl_easy_setopt(eh, CURLOPT_MAXREDIRS, 10L);
        curl_easy_setopt(eh, CURLOPT_SSL_VERIFYPEER, 1L);
        curl_easy_setopt(eh, CURLOPT_CONNECTTIMEOUT, 20L);
        curl_easy_setopt(eh, CURLOPT_LOW_SPEED_LIMIT, 1024L);
        curl_easy_setopt(eh, CURLOPT_LOW_SPEED_TIME, 30L);
        curl_easy_setopt(eh, CURLOPT_USERAGENT, "NetHub/1.0");
        curl_easy_setopt(eh, CURLOPT_PRIVATE, ctx.get());
        curl_easy_setopt(eh, CURLOPT_WRITEFUNCTION, +write_cb);
        curl_easy_setopt(eh, CURLOPT_WRITEDATA, ctx.get());

        if (!task.record.cookies.empty()) {
            curl_easy_setopt(eh, CURLOPT_COOKIE, task.record.cookies.c_str());
        }
        if (!task.record.referrer.empty()) {
            curl_easy_setopt(eh, CURLOPT_REFERER, task.record.referrer.c_str());
        }
        if (task.record.supports_range && task.record.total_bytes > 0) {
            std::string range =
                std::to_string(seg.current_offset) + "-" + std::to_string(seg.end_offset);
            curl_easy_setopt(eh, CURLOPT_RANGE, range.c_str());
        }

        seg.state = SegmentState::Running;
        curl_multi_add_handle(multi.get(), eh);
        contexts.emplace(eh, std::move(ctx));
        task.transfers.push_back(std::move(xfer));
    };

    auto detach_all = [&](ActiveTaskState& task) {
        for (auto& xfer : task.transfers) {
            if (xfer->easy != nullptr) {
                flush_transfer_buffer(task, *xfer);
                curl_multi_remove_handle(multi.get(), xfer->easy);
                contexts.erase(xfer->easy);
                curl_easy_cleanup(xfer->easy);
                xfer->easy = nullptr;
            }
        }
        task.transfers.clear();
    };

    while (!stop_requested_) {
      try {
        std::vector<int64_t> to_start;
        {
            std::scoped_lock lock(mutex_);
            const uint32_t max_conc = std::max<uint32_t>(1, settings_.Get().max_concurrent_downloads);
            if (active_tasks_.size() < max_conc) {
                for (const auto& rec : store_.ListDownloads()) {
                    if (rec.status == DownloadStatus::Queued &&
                        active_tasks_.find(rec.id) == active_tasks_.end()) {
                        to_start.push_back(rec.id);
                        if (active_tasks_.size() + to_start.size() >= max_conc) {
                            break;
                        }
                    }
                }
            }
        }

        for (int64_t id : to_start) {
            std::optional<DownloadRecord> rec_opt;
            {
                std::scoped_lock lock(mutex_);
                rec_opt = store_.GetDownload(id);
                if (rec_opt) {
                    rec_opt->status = DownloadStatus::Probing;
                    store_.UpdateDownload(*rec_opt);
                }
            }
            if (!rec_opt) continue;

            event_bus_.Publish(nethub::core::DownloadStatusChangedEvent{
                id, "Probing", "Checking server capabilities"});

            const ProbeResult probe = ProbeUrl(rec_opt->url, rec_opt->cookies, rec_opt->referrer);

            std::scoped_lock lock(mutex_);
            rec_opt = store_.GetDownload(id);
            if (!rec_opt || rec_opt->status != DownloadStatus::Probing) {
                continue;  // paused, cancelled or removed while probing
            }
            if (!probe.ok) {
                rec_opt->status = DownloadStatus::Failed;
                rec_opt->error_message = probe.error;
                store_.UpdateDownload(*rec_opt);
                event_bus_.Publish(nethub::core::DownloadStatusChangedEvent{
                    id, "Failed", probe.error});
                logger_.Error("Download", "Probe failed for #" + std::to_string(id) + ": " + probe.error);
                continue;
            }

            auto task = std::make_shared<ActiveTaskState>();
            task->record = std::move(*rec_opt);
            task->limiter.SetLimitBytesPerSec(task->record.speed_limit_bps);

            const bool etag_changed = !task->record.etag.empty() && !probe.etag.empty() &&
                                      task->record.etag != probe.etag;
            const bool mtime_changed = !task->record.last_modified.empty() &&
                                       !probe.last_modified.empty() &&
                                       task->record.last_modified != probe.last_modified;

            const std::filesystem::path part_path =
                nethub::core::Utf8ToPath(task->record.dest_path + ".part");

            if (task->record.segments.empty() || etag_changed || mtime_changed ||
                !std::filesystem::exists(part_path)) {
                if (etag_changed || mtime_changed) {
                    std::error_code ec;
                    std::filesystem::remove(part_path, ec);
                }
                task->record.downloaded_bytes = 0;
                task->record.total_bytes = probe.total_bytes;
                task->record.supports_range = probe.supports_range;
                task->record.etag = probe.etag;
                task->record.last_modified = probe.last_modified;
                if (!probe.suggested_filename.empty()) {
                    const std::string safe_name = SanitizeFilename(probe.suggested_filename);
                    const auto parent = nethub::core::Utf8ToPath(task->record.dest_path).parent_path();
                    if (safe_name != task->record.filename) {
                        const auto unique = MakeUniquePath(
                            parent / nethub::core::Utf8ToPath(safe_name), store_.ListDownloads(), id);
                        task->record.filename = nethub::core::PathToUtf8(unique.filename());
                        task->record.dest_path = nethub::core::PathToUtf8(unique);
                    }
                }
                task->record.segments = SegmentScheduler::CreateInitialSegments(
                    task->record.total_bytes, task->record.segment_count, task->record.supports_range);
            }

            const std::filesystem::path actual_part =
                nethub::core::Utf8ToPath(task->record.dest_path + ".part");
            if (!task->writer.Open(actual_part, task->record.total_bytes, probe.known_size)) {
                task->record.status = DownloadStatus::Failed;
                task->record.error_message = "Cannot open .part file for writing";
                store_.UpdateDownload(task->record);
                event_bus_.Publish(nethub::core::DownloadStatusChangedEvent{
                    id, "Failed", task->record.error_message});
                continue;
            }

            task->record.status = DownloadStatus::Downloading;
            store_.UpdateDownload(task->record);
            store_.SaveSegments(task->record.id, task->record.segments);
            active_tasks_.emplace(id, task);

            for (auto& seg : task->record.segments) {
                if (seg.state != SegmentState::Completed &&
                    (!task->record.supports_range || seg.RemainingBytes(true) > 0 ||
                     task->record.total_bytes == 0)) {
                    attach_segment(*task, seg.index);
                } else if (seg.state != SegmentState::Completed) {
                    seg.state = SegmentState::Completed;
                }
            }

            event_bus_.Publish(nethub::core::DownloadStatusChangedEvent{
                id, "Downloading", "Started"});
        }

        // Unpause rate-limited handles and launch delayed retries.
        // The lock covers curl_multi_perform too: its callbacks modify the records the UI reads.
        const auto now = std::chrono::steady_clock::now();
        std::unique_lock state_lock(mutex_);
        for (auto& [id, task] : active_tasks_) {
            std::vector<uint32_t> due;
            auto& list = task->transfers;
            for (auto it = list.begin(); it != list.end();) {
                auto& xfer = **it;
                if (xfer.paused_for_rate && xfer.easy != nullptr) {
                    xfer.paused_for_rate = false;
                    curl_easy_pause(xfer.easy, CURLPAUSE_CONT);
                }
                if (xfer.waiting_retry && now >= xfer.retry_at) {
                    due.push_back(xfer.segment_index);
                    it = list.erase(it);
                } else {
                    ++it;
                }
            }
            for (const uint32_t index : due) {
                attach_segment(*task, index);
            }
        }

        int still_running = 0;
        curl_multi_perform(multi.get(), &still_running);

        CURLMsg* msg = nullptr;
        int msgs_left = 0;
        while ((msg = curl_multi_info_read(multi.get(), &msgs_left)) != nullptr) {
            if (msg->msg != CURLMSG_DONE) continue;

            CURL* eh = msg->easy_handle;
            const CURLcode result = msg->data.result;
            auto ctx_it = contexts.find(eh);
            if (ctx_it == contexts.end()) {
                curl_multi_remove_handle(multi.get(), eh);
                curl_easy_cleanup(eh);
                continue;
            }

            auto* task = ctx_it->second->task;
            auto* xfer = ctx_it->second->transfer;

            const bool flushed = flush_transfer_buffer(*task, *xfer);
            long http_code = 0;
            curl_easy_getinfo(eh, CURLINFO_RESPONSE_CODE, &http_code);

            curl_multi_remove_handle(multi.get(), eh);
            curl_easy_cleanup(eh);
            xfer->easy = nullptr;
            contexts.erase(ctx_it);

            Segment* seg = nullptr;
            for (auto& s : task->record.segments) {
                if (s.index == xfer->segment_index) {
                    seg = &s;
                    break;
                }
            }

            if (seg) {
                const bool ranged = task->record.supports_range && task->record.total_bytes > 0;
                const bool http_ok = ranged ? http_code == 206 : (http_code >= 200 && http_code < 300);
                // A ranged segment is done only when every byte of it is on disk.
                const bool seg_done =
                    flushed && http_ok &&
                    (ranged ? seg->current_offset > seg->end_offset
                            : result == CURLE_OK && seg->current_offset >= task->record.total_bytes);
                const uint32_t index = seg->index;

                if (seg_done) {
                    seg->state = SegmentState::Completed;
                    std::erase_if(task->transfers, [&](const auto& t) { return t.get() == xfer; });
                    if (ranged) {
                        // Split only from what is really written, or buffered bytes count twice.
                        for (auto& other : task->transfers) {
                            flush_transfer_buffer(*task, *other);
                        }
                        if (auto spawned = SegmentScheduler::TrySplitLargestSegment(
                                task->record.segments)) {
                            attach_segment(*task, spawned->index);
                        }
                    }
                } else if (!task->pause_requested && !task->cancel_requested && !stop_requested_) {
                    const std::string reason =
                        !flushed ? "Disk write failed"
                        : (http_code != 0 && !http_ok) ? "HTTP " + std::to_string(http_code)
                        : result == CURLE_OK ? "Incomplete response"
                                             : curl_easy_strerror(result);
                    if (seg->retry_count < 5) {
                        ++seg->retry_count;
                        const int delay_sec = 1 << std::min<uint32_t>(seg->retry_count - 1, 4);
                        xfer->waiting_retry = true;
                        xfer->retry_at = now + std::chrono::seconds(delay_sec);
                        seg->state = SegmentState::Pending;
                        logger_.Warn("Download", "Segment #" + std::to_string(index) + " " + reason +
                                                     ", retry in " + std::to_string(delay_sec) + "s");
                    } else {
                        seg->state = SegmentState::Failed;
                        task->record.error_message = reason;
                    }
                }
            }
        }

        // Handle pauses, cancellations, completions, and progress events
        std::vector<int64_t> finished_ids;
        {
            for (auto& [id, task] : active_tasks_) {
                if (task->cancel_requested || task->pause_requested) {
                    detach_all(*task);
                    task->writer.Close();

                    std::error_code ec;
                    if (task->remove_requested) {
                        std::filesystem::remove(
                            nethub::core::Utf8ToPath(task->record.dest_path + ".part"), ec);
                        store_.DeleteDownload(id);
                        finished_ids.push_back(id);
                        continue;
                    }
                    if (task->cancel_requested) {
                        task->record.status = DownloadStatus::Cancelled;
                        std::filesystem::remove(
                            nethub::core::Utf8ToPath(task->record.dest_path + ".part"), ec);
                    } else {
                        task->record.status = DownloadStatus::Paused;
                        for (auto& s : task->record.segments) {
                            if (s.state == SegmentState::Running) {
                                s.state = SegmentState::Paused;
                            }
                        }
                    }
                    store_.UpdateDownload(task->record);
                    store_.SaveSegments(task->record.id, task->record.segments);
                    event_bus_.Publish(nethub::core::DownloadStatusChangedEvent{
                        id, std::string(ToString(task->record.status)), ""});
                    finished_ids.push_back(id);
                    continue;
                }

                bool any_active = false;
                bool any_failed = false;
                uint32_t running_segs = 0;
                for (const auto& s : task->record.segments) {
                    if (s.state == SegmentState::Running || s.state == SegmentState::Pending) {
                        any_active = true;
                        if (s.state == SegmentState::Running) {
                            ++running_segs;
                        }
                    } else if (s.state == SegmentState::Failed) {
                        any_failed = true;
                    }
                }

                if (!any_active) {
                    if (any_failed) {
                        task->writer.Close();
                        task->record.status = DownloadStatus::Failed;
                        store_.UpdateDownload(task->record);
                        store_.SaveSegments(task->record.id, task->record.segments);
                        event_bus_.Publish(nethub::core::DownloadStatusChangedEvent{
                            id, "Failed", task->record.error_message});
                    } else {
                        task->writer.Close();
                        auto target = nethub::core::Utf8ToPath(task->record.dest_path);
                        std::error_code ec;
                        if (!task->record.supports_range || task->record.total_bytes == 0) {
                            // Drop leftovers of an earlier, longer attempt.
                            std::filesystem::resize_file(task->writer.PartPath(),
                                                         task->record.downloaded_bytes, ec);
                        }
                        if (std::filesystem::exists(target, ec)) {
                            // Never overwrite a file that appeared while downloading.
                            target = MakeUniquePath(target, store_.ListDownloads(), id);
                            task->record.dest_path = nethub::core::PathToUtf8(target);
                            task->record.filename = nethub::core::PathToUtf8(target.filename());
                        }
                        if (task->writer.FinalizeTo(target)) {
                            if (task->record.total_bytes == 0) {
                                task->record.total_bytes = task->record.downloaded_bytes;
                            }
                            task->record.status = DownloadStatus::Completed;
                            store_.UpdateDownload(task->record);
                            store_.SaveSegments(task->record.id, task->record.segments);
                            event_bus_.Publish(nethub::core::DownloadStatusChangedEvent{
                                id, "Completed", "Download finished"});
                            logger_.Info("Download", "Completed #" + std::to_string(id));
                        } else {
                            task->record.status = DownloadStatus::Failed;
                            task->record.error_message = "Failed to finalize output file";
                            store_.UpdateDownload(task->record);
                            event_bus_.Publish(nethub::core::DownloadStatusChangedEvent{
                                id, "Failed", task->record.error_message});
                        }
                    }
                    finished_ids.push_back(id);
                    continue;
                }

                const double tick_sec =
                    std::chrono::duration<double>(now - task->last_tick).count();
                if (tick_sec >= 0.5) {
                    // Haluskan (EWMA, konstanta waktu ~3 dtk) supaya angka stabil seperti IDM.
                    const double instant =
                        static_cast<double>(task->bytes_since_last_tick) / tick_sec;
                    if (task->current_speed_bps <= 0.0 || instant <= 0.0) {
                        task->current_speed_bps = instant;
                    } else {
                        const double alpha = 1.0 - std::exp(-tick_sec / 3.0);
                        task->current_speed_bps += alpha * (instant - task->current_speed_bps);
                    }
                    task->bytes_since_last_tick = 0;
                    task->last_tick = now;
                    event_bus_.Publish(nethub::core::DownloadProgressEvent{
                        id,
                        task->record.downloaded_bytes,
                        task->record.total_bytes,
                        task->current_speed_bps,
                        running_segs});
                }

                if (std::chrono::duration<double>(now - task->last_db_flush).count() >= 2.0) {
                    task->last_db_flush = now;
                    store_.UpdateDownload(task->record);
                    store_.SaveSegments(task->record.id, task->record.segments);
                }
            }

            for (int64_t id : finished_ids) {
                active_tasks_.erase(id);
            }
        }

        state_lock.unlock();
        if (still_running > 0) {
            curl_multi_wait(multi.get(), nullptr, 0, 25, nullptr);
        } else {
            std::unique_lock lock(mutex_);
            cv_.wait_for(lock, std::chrono::milliseconds(50));
        }
      } catch (const std::exception& ex) {
          logger_.Error("Download", std::string("Worker error: ") + ex.what());
          std::this_thread::sleep_for(std::chrono::milliseconds(500));
      }
    }

    // Shutting down: keep progress and queue the downloads again for the next start.
    try {
        std::scoped_lock lock(mutex_);
        for (auto& [id, task] : active_tasks_) {
            detach_all(*task);
            task->writer.Close();
            if (task->remove_requested) {
                store_.DeleteDownload(id);
                continue;
            }
            task->record.status = task->cancel_requested ? DownloadStatus::Cancelled
                                  : task->pause_requested ? DownloadStatus::Paused
                                                          : DownloadStatus::Queued;
            store_.UpdateDownload(task->record);
            store_.SaveSegments(id, task->record.segments);
        }
        active_tasks_.clear();
    } catch (const std::exception& ex) {
        logger_.Error("Download", std::string("Shutdown error: ") + ex.what());
    }
}

}  // namespace nethub::download
