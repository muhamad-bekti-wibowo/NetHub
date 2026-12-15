#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

struct sqlite3;
struct sqlite3_stmt;

namespace nethub::core {

class Statement {
public:
    Statement(sqlite3* db, std::string_view sql);
    ~Statement();

    Statement(const Statement&) = delete;
    Statement& operator=(const Statement&) = delete;
    Statement(Statement&& other) noexcept;
    Statement& operator=(Statement&& other) noexcept;

    void BindInt(int index, int value);
    void BindInt64(int index, int64_t value);
    void BindText(int index, std::string_view text);
    void BindNull(int index);

    // Returns true if a row is available (SQLITE_ROW), false if done (SQLITE_DONE).
    bool Step();
    void Execute();
    void Reset();

    [[nodiscard]] int ColumnInt(int col) const;
    [[nodiscard]] int64_t ColumnInt64(int col) const;
    [[nodiscard]] std::string ColumnText(int col) const;
    [[nodiscard]] bool IsColumnNull(int col) const;

private:
    sqlite3* db_{nullptr};
    sqlite3_stmt* stmt_{nullptr};
};

class Database {
public:
    explicit Database(std::filesystem::path db_path);
    ~Database();

    Database(const Database&) = delete;
    Database& operator=(const Database&) = delete;
    Database(Database&&) noexcept = default;
    Database& operator=(Database&&) noexcept = default;

    void Migrate();
    void Execute(std::string_view sql);
    [[nodiscard]] Statement Prepare(std::string_view sql);
    [[nodiscard]] int64_t LastInsertRowId() const;

    class Transaction {
    public:
        explicit Transaction(Database& db);
        ~Transaction();
        Transaction(const Transaction&) = delete;
        Transaction& operator=(const Transaction&) = delete;

        void Commit();

    private:
        Database& db_;
        bool committed_{false};
    };

private:
    struct SqliteDeleter {
        void operator()(sqlite3* ptr) const noexcept;
    };

    std::filesystem::path path_;
    std::unique_ptr<sqlite3, SqliteDeleter> handle_;
};

}  // namespace nethub::core
