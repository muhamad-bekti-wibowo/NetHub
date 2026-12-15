#include "nethub/core/Database.hpp"
#include "nethub/core/PathUtils.hpp"

#include <sqlite3.h>
#include <stdexcept>
#include <utility>

namespace nethub::core {

Statement::Statement(sqlite3* db, std::string_view sql) : db_(db) {
    const int rc = sqlite3_prepare_v2(db_, sql.data(), static_cast<int>(sql.size()), &stmt_, nullptr);
    if (rc != SQLITE_OK) {
        throw std::runtime_error(std::string("SQLite prepare failed: ") + sqlite3_errmsg(db_));
    }
}

Statement::~Statement() {
    if (stmt_) {
        sqlite3_finalize(stmt_);
    }
}

Statement::Statement(Statement&& other) noexcept
    : db_(other.db_), stmt_(std::exchange(other.stmt_, nullptr)) {}

Statement& Statement::operator=(Statement&& other) noexcept {
    if (this != &other) {
        if (stmt_) {
            sqlite3_finalize(stmt_);
        }
        db_ = other.db_;
        stmt_ = std::exchange(other.stmt_, nullptr);
    }
    return *this;
}

void Statement::BindInt(int index, int value) {
    if (sqlite3_bind_int(stmt_, index, value) != SQLITE_OK) {
        throw std::runtime_error(sqlite3_errmsg(db_));
    }
}

void Statement::BindInt64(int index, int64_t value) {
    if (sqlite3_bind_int64(stmt_, index, value) != SQLITE_OK) {
        throw std::runtime_error(sqlite3_errmsg(db_));
    }
}

void Statement::BindText(int index, std::string_view text) {
    if (sqlite3_bind_text(stmt_, index, text.data(), static_cast<int>(text.size()),
                          SQLITE_TRANSIENT) != SQLITE_OK) {
        throw std::runtime_error(sqlite3_errmsg(db_));
    }
}

void Statement::BindNull(int index) {
    if (sqlite3_bind_null(stmt_, index) != SQLITE_OK) {
        throw std::runtime_error(sqlite3_errmsg(db_));
    }
}

bool Statement::Step() {
    const int rc = sqlite3_step(stmt_);
    if (rc == SQLITE_ROW) {
        return true;
    }
    if (rc == SQLITE_DONE) {
        return false;
    }
    throw std::runtime_error(std::string("SQLite step failed: ") + sqlite3_errmsg(db_));
}

void Statement::Execute() {
    while (Step()) {
    }
}

void Statement::Reset() {
    sqlite3_reset(stmt_);
    sqlite3_clear_bindings(stmt_);
}

int Statement::ColumnInt(int col) const {
    return sqlite3_column_int(stmt_, col);
}

int64_t Statement::ColumnInt64(int col) const {
    return sqlite3_column_int64(stmt_, col);
}

std::string Statement::ColumnText(int col) const {
    const auto* txt = reinterpret_cast<const char*>(sqlite3_column_text(stmt_, col));
    const int len = sqlite3_column_bytes(stmt_, col);
    return txt ? std::string(txt, static_cast<size_t>(len)) : std::string{};
}

bool Statement::IsColumnNull(int col) const {
    return sqlite3_column_type(stmt_, col) == SQLITE_NULL;
}

void Database::SqliteDeleter::operator()(sqlite3* ptr) const noexcept {
    if (ptr) {
        sqlite3_close_v2(ptr);
    }
}

Database::Database(std::filesystem::path db_path) : path_(std::move(db_path)) {
    std::error_code ec;
    if (path_.has_parent_path()) {
        std::filesystem::create_directories(path_.parent_path(), ec);
    }

    sqlite3* raw_db = nullptr;
    const std::string utf8_path = PathToUtf8(path_);
    const int rc = sqlite3_open_v2(utf8_path.c_str(), &raw_db,
                                   SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE | SQLITE_OPEN_FULLMUTEX,
                                   nullptr);
    handle_.reset(raw_db);
    if (rc != SQLITE_OK) {
        const std::string err = raw_db ? sqlite3_errmsg(raw_db) : "out of memory";
        handle_.reset();
        throw std::runtime_error("SQLite open failed: " + err);
    }

    sqlite3_busy_timeout(handle_.get(), 5000);
    Execute("PRAGMA journal_mode=WAL;");
    Execute("PRAGMA foreign_keys=ON;");
}

Database::~Database() = default;

void Database::Execute(std::string_view sql) {
    char* err_msg = nullptr;
    const std::string sql_str(sql);
    const int rc = sqlite3_exec(handle_.get(), sql_str.c_str(), nullptr, nullptr, &err_msg);
    if (rc != SQLITE_OK) {
        std::string msg = err_msg ? err_msg : sqlite3_errmsg(handle_.get());
        sqlite3_free(err_msg);
        throw std::runtime_error("SQLite exec failed: " + msg);
    }
}

Statement Database::Prepare(std::string_view sql) {
    return Statement(handle_.get(), sql);
}

int64_t Database::LastInsertRowId() const {
    return sqlite3_last_insert_rowid(handle_.get());
}

void Database::Migrate() {
    Transaction tx(*this);
    Execute(R"SQL(
        CREATE TABLE IF NOT EXISTS schema_version (
            version INTEGER PRIMARY KEY
        );
        CREATE TABLE IF NOT EXISTS downloads (
            id INTEGER PRIMARY KEY AUTOINCREMENT,
            url TEXT NOT NULL,
            dest_path TEXT NOT NULL,
            filename TEXT NOT NULL,
            category TEXT NOT NULL DEFAULT 'Other',
            status TEXT NOT NULL,
            total_bytes INTEGER NOT NULL DEFAULT 0,
            downloaded_bytes INTEGER NOT NULL DEFAULT 0,
            segment_count INTEGER NOT NULL DEFAULT 8,
            supports_range INTEGER NOT NULL DEFAULT 0,
            etag TEXT NOT NULL DEFAULT '',
            last_modified TEXT NOT NULL DEFAULT '',
            cookies TEXT NOT NULL DEFAULT '',
            referrer TEXT NOT NULL DEFAULT '',
            queue_order INTEGER NOT NULL DEFAULT 0,
            speed_limit_bps INTEGER NOT NULL DEFAULT 0,
            error_message TEXT NOT NULL DEFAULT '',
            created_at INTEGER NOT NULL,
            updated_at INTEGER NOT NULL
        );
        CREATE TABLE IF NOT EXISTS segments (
            id INTEGER PRIMARY KEY AUTOINCREMENT,
            download_id INTEGER NOT NULL,
            segment_index INTEGER NOT NULL,
            start_offset INTEGER NOT NULL,
            current_offset INTEGER NOT NULL,
            end_offset INTEGER NOT NULL,
            state INTEGER NOT NULL DEFAULT 0,
            FOREIGN KEY(download_id) REFERENCES downloads(id) ON DELETE CASCADE
        );
        CREATE INDEX IF NOT EXISTS idx_segments_download ON segments(download_id);
        CREATE TABLE IF NOT EXISTS ftp_users (
            id INTEGER PRIMARY KEY AUTOINCREMENT,
            username TEXT NOT NULL UNIQUE,
            password_hash TEXT NOT NULL,
            salt TEXT NOT NULL,
            root_path TEXT NOT NULL,
            can_read INTEGER NOT NULL DEFAULT 1,
            can_write INTEGER NOT NULL DEFAULT 0,
            can_delete INTEGER NOT NULL DEFAULT 0,
            enabled INTEGER NOT NULL DEFAULT 1,
            created_at INTEGER NOT NULL
        );
        CREATE TABLE IF NOT EXISTS transfer_log (
            id INTEGER PRIMARY KEY AUTOINCREMENT,
            username TEXT NOT NULL,
            action TEXT NOT NULL,
            remote_path TEXT NOT NULL,
            bytes INTEGER NOT NULL DEFAULT 0,
            success INTEGER NOT NULL DEFAULT 1,
            created_at INTEGER NOT NULL
        );
        CREATE INDEX IF NOT EXISTS idx_transfer_log_created ON transfer_log(created_at);
        INSERT OR IGNORE INTO schema_version(version) VALUES (1);
    )SQL");
    tx.Commit();
}

Database::Transaction::Transaction(Database& db) : db_(db) {
    db_.Execute("BEGIN IMMEDIATE;");
}

Database::Transaction::~Transaction() {
    if (!committed_) {
        try {
            db_.Execute("ROLLBACK;");
        } catch (...) {
        }
    }
}

void Database::Transaction::Commit() {
    if (!committed_) {
        db_.Execute("COMMIT;");
        committed_ = true;
    }
}

}  // namespace nethub::core
