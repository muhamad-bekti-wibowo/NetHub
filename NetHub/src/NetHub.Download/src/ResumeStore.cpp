#include "nethub/download/ResumeStore.hpp"

#include <chrono>

namespace nethub::download {

namespace {

int64_t UnixNow() {
    return std::chrono::duration_cast<std::chrono::seconds>(
               std::chrono::system_clock::now().time_since_epoch())
        .count();
}

}  // namespace

std::string_view ToString(DownloadStatus status) noexcept {
    switch (status) {
        case DownloadStatus::Queued:
            return "Queued";
        case DownloadStatus::Probing:
            return "Probing";
        case DownloadStatus::Downloading:
            return "Downloading";
        case DownloadStatus::Paused:
            return "Paused";
        case DownloadStatus::Completed:
            return "Completed";
        case DownloadStatus::Failed:
            return "Failed";
        case DownloadStatus::Cancelled:
            return "Cancelled";
    }
    return "Queued";
}

DownloadStatus DownloadStatusFromString(std::string_view s) noexcept {
    if (s == "Probing") return DownloadStatus::Probing;
    if (s == "Downloading") return DownloadStatus::Downloading;
    if (s == "Paused") return DownloadStatus::Paused;
    if (s == "Completed") return DownloadStatus::Completed;
    if (s == "Failed") return DownloadStatus::Failed;
    if (s == "Cancelled") return DownloadStatus::Cancelled;
    return DownloadStatus::Queued;
}

ResumeStore::ResumeStore(nethub::core::Database& db) : db_(db) {}

int64_t ResumeStore::InsertDownload(DownloadRecord& record) {
    const int64_t now = UnixNow();
    record.created_at = now;
    record.updated_at = now;

    nethub::core::Database::Transaction tx(db_);
    auto stmt = db_.Prepare(R"SQL(
        INSERT INTO downloads (
            url, dest_path, filename, category, status,
            total_bytes, downloaded_bytes, segment_count, supports_range,
            etag, last_modified, cookies, referrer,
            queue_order, speed_limit_bps, error_message, created_at, updated_at
        ) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?);
    )SQL");
    stmt.BindText(1, record.url);
    stmt.BindText(2, record.dest_path);
    stmt.BindText(3, record.filename);
    stmt.BindText(4, record.category);
    stmt.BindText(5, ToString(record.status));
    stmt.BindInt64(6, static_cast<int64_t>(record.total_bytes));
    stmt.BindInt64(7, static_cast<int64_t>(record.downloaded_bytes));
    stmt.BindInt(8, static_cast<int>(record.segment_count));
    stmt.BindInt(9, record.supports_range ? 1 : 0);
    stmt.BindText(10, record.etag);
    stmt.BindText(11, record.last_modified);
    stmt.BindText(12, record.cookies);
    stmt.BindText(13, record.referrer);
    stmt.BindInt64(14, record.queue_order);
    stmt.BindInt64(15, static_cast<int64_t>(record.speed_limit_bps));
    stmt.BindText(16, record.error_message);
    stmt.BindInt64(17, record.created_at);
    stmt.BindInt64(18, record.updated_at);
    stmt.Execute();

    record.id = db_.LastInsertRowId();
    if (record.queue_order == 0) {
        record.queue_order = record.id;
        auto qstmt = db_.Prepare("UPDATE downloads SET queue_order = ? WHERE id = ?;");
        qstmt.BindInt64(1, record.queue_order);
        qstmt.BindInt64(2, record.id);
        qstmt.Execute();
    }
    tx.Commit();
    return record.id;
}

void ResumeStore::UpdateDownload(const DownloadRecord& record) {
    auto stmt = db_.Prepare(R"SQL(
        UPDATE downloads SET
            dest_path = ?, filename = ?, category = ?, status = ?,
            total_bytes = ?, downloaded_bytes = ?, segment_count = ?, supports_range = ?,
            etag = ?, last_modified = ?, queue_order = ?, speed_limit_bps = ?,
            error_message = ?, updated_at = ?
        WHERE id = ?;
    )SQL");
    stmt.BindText(1, record.dest_path);
    stmt.BindText(2, record.filename);
    stmt.BindText(3, record.category);
    stmt.BindText(4, ToString(record.status));
    stmt.BindInt64(5, static_cast<int64_t>(record.total_bytes));
    stmt.BindInt64(6, static_cast<int64_t>(record.downloaded_bytes));
    stmt.BindInt(7, static_cast<int>(record.segment_count));
    stmt.BindInt(8, record.supports_range ? 1 : 0);
    stmt.BindText(9, record.etag);
    stmt.BindText(10, record.last_modified);
    stmt.BindInt64(11, record.queue_order);
    stmt.BindInt64(12, static_cast<int64_t>(record.speed_limit_bps));
    stmt.BindText(13, record.error_message);
    stmt.BindInt64(14, UnixNow());
    stmt.BindInt64(15, record.id);
    stmt.Execute();
}

void ResumeStore::SaveSegments(int64_t download_id, const std::vector<Segment>& segments) {
    nethub::core::Database::Transaction tx(db_);
    auto del = db_.Prepare("DELETE FROM segments WHERE download_id = ?;");
    del.BindInt64(1, download_id);
    del.Execute();

    auto ins = db_.Prepare(R"SQL(
        INSERT INTO segments (download_id, segment_index, start_offset, current_offset, end_offset, state)
        VALUES (?, ?, ?, ?, ?, ?);
    )SQL");
    for (const auto& seg : segments) {
        ins.Reset();
        ins.BindInt64(1, download_id);
        ins.BindInt(2, static_cast<int>(seg.index));
        ins.BindInt64(3, static_cast<int64_t>(seg.start_offset));
        ins.BindInt64(4, static_cast<int64_t>(seg.current_offset));
        ins.BindInt64(5, static_cast<int64_t>(seg.end_offset));
        ins.BindInt(6, static_cast<int>(seg.state));
        ins.Execute();
    }
    tx.Commit();
}

void ResumeStore::UpdateSegmentProgress(int64_t download_id, const Segment& segment) {
    auto stmt = db_.Prepare(R"SQL(
        UPDATE segments SET current_offset = ?, end_offset = ?, state = ?
        WHERE download_id = ? AND segment_index = ?;
    )SQL");
    stmt.BindInt64(1, static_cast<int64_t>(segment.current_offset));
    stmt.BindInt64(2, static_cast<int64_t>(segment.end_offset));
    stmt.BindInt(3, static_cast<int>(segment.state));
    stmt.BindInt64(4, download_id);
    stmt.BindInt(5, static_cast<int>(segment.index));
    stmt.Execute();
}

void ResumeStore::DeleteDownload(int64_t download_id) {
    auto stmt = db_.Prepare("DELETE FROM downloads WHERE id = ?;");
    stmt.BindInt64(1, download_id);
    stmt.Execute();
}

void ResumeStore::UpdateQueueOrder(int64_t download_id, int64_t queue_order) {
    auto stmt = db_.Prepare("UPDATE downloads SET queue_order = ?, updated_at = ? WHERE id = ?;");
    stmt.BindInt64(1, queue_order);
    stmt.BindInt64(2, UnixNow());
    stmt.BindInt64(3, download_id);
    stmt.Execute();
}

std::optional<DownloadRecord> ResumeStore::GetDownload(int64_t download_id) {
    auto stmt = db_.Prepare(R"SQL(
        SELECT id, url, dest_path, filename, category, status,
               total_bytes, downloaded_bytes, segment_count, supports_range,
               etag, last_modified, cookies, referrer,
               queue_order, speed_limit_bps, error_message, created_at, updated_at
        FROM downloads WHERE id = ?;
    )SQL");
    stmt.BindInt64(1, download_id);
    if (!stmt.Step()) {
        return std::nullopt;
    }

    DownloadRecord rec;
    rec.id = stmt.ColumnInt64(0);
    rec.url = stmt.ColumnText(1);
    rec.dest_path = stmt.ColumnText(2);
    rec.filename = stmt.ColumnText(3);
    rec.category = stmt.ColumnText(4);
    rec.status = DownloadStatusFromString(stmt.ColumnText(5));
    rec.total_bytes = static_cast<uint64_t>(stmt.ColumnInt64(6));
    rec.downloaded_bytes = static_cast<uint64_t>(stmt.ColumnInt64(7));
    rec.segment_count = static_cast<uint32_t>(stmt.ColumnInt(8));
    rec.supports_range = stmt.ColumnInt(9) != 0;
    rec.etag = stmt.ColumnText(10);
    rec.last_modified = stmt.ColumnText(11);
    rec.cookies = stmt.ColumnText(12);
    rec.referrer = stmt.ColumnText(13);
    rec.queue_order = stmt.ColumnInt64(14);
    rec.speed_limit_bps = static_cast<uint64_t>(stmt.ColumnInt64(15));
    rec.error_message = stmt.ColumnText(16);
    rec.created_at = stmt.ColumnInt64(17);
    rec.updated_at = stmt.ColumnInt64(18);
    rec.segments = LoadSegments(rec.id);
    return rec;
}

std::vector<DownloadRecord> ResumeStore::ListDownloads() {
    std::vector<DownloadRecord> result;
    auto stmt = db_.Prepare(R"SQL(
        SELECT id, url, dest_path, filename, category, status,
               total_bytes, downloaded_bytes, segment_count, supports_range,
               etag, last_modified, cookies, referrer,
               queue_order, speed_limit_bps, error_message, created_at, updated_at
        FROM downloads ORDER BY queue_order ASC, id ASC;
    )SQL");

    while (stmt.Step()) {
        DownloadRecord rec;
        rec.id = stmt.ColumnInt64(0);
        rec.url = stmt.ColumnText(1);
        rec.dest_path = stmt.ColumnText(2);
        rec.filename = stmt.ColumnText(3);
        rec.category = stmt.ColumnText(4);
        rec.status = DownloadStatusFromString(stmt.ColumnText(5));
        rec.total_bytes = static_cast<uint64_t>(stmt.ColumnInt64(6));
        rec.downloaded_bytes = static_cast<uint64_t>(stmt.ColumnInt64(7));
        rec.segment_count = static_cast<uint32_t>(stmt.ColumnInt(8));
        rec.supports_range = stmt.ColumnInt(9) != 0;
        rec.etag = stmt.ColumnText(10);
        rec.last_modified = stmt.ColumnText(11);
        rec.cookies = stmt.ColumnText(12);
        rec.referrer = stmt.ColumnText(13);
        rec.queue_order = stmt.ColumnInt64(14);
        rec.speed_limit_bps = static_cast<uint64_t>(stmt.ColumnInt64(15));
        rec.error_message = stmt.ColumnText(16);
        rec.created_at = stmt.ColumnInt64(17);
        rec.updated_at = stmt.ColumnInt64(18);
        result.push_back(std::move(rec));
    }

    for (auto& rec : result) {
        rec.segments = LoadSegments(rec.id);
    }
    return result;
}

std::vector<Segment> ResumeStore::LoadSegments(int64_t download_id) {
    std::vector<Segment> segs;
    auto stmt = db_.Prepare(R"SQL(
        SELECT id, segment_index, start_offset, current_offset, end_offset, state
        FROM segments WHERE download_id = ? ORDER BY segment_index ASC;
    )SQL");
    stmt.BindInt64(1, download_id);
    while (stmt.Step()) {
        Segment s;
        s.id = stmt.ColumnInt64(0);
        s.index = static_cast<uint32_t>(stmt.ColumnInt(1));
        s.start_offset = static_cast<uint64_t>(stmt.ColumnInt64(2));
        s.current_offset = static_cast<uint64_t>(stmt.ColumnInt64(3));
        s.end_offset = static_cast<uint64_t>(stmt.ColumnInt64(4));
        s.state = static_cast<SegmentState>(stmt.ColumnInt(5));
        segs.push_back(s);
    }
    return segs;
}

}  // namespace nethub::download
