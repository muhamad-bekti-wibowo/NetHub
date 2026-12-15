#include "nethub/ftp/UserStore.hpp"

#include <Windows.h>
#include <bcrypt.h>

#include <array>
#include <chrono>
#include <iomanip>
#include <sstream>
#include <stdexcept>
#include <vector>

#pragma comment(lib, "bcrypt.lib")

namespace nethub::ftp {

namespace {

constexpr ULONG kPbkdf2Iterations = 100000;
constexpr size_t kDerivedKeyBytes = 32;

struct AlgDeleter {
    void operator()(BCRYPT_ALG_HANDLE h) const noexcept {
        if (h) BCryptCloseAlgorithmProvider(h, 0);
    }
};

using UniqueAlg = std::unique_ptr<void, AlgDeleter>;

std::string BytesToHex(const uint8_t* data, size_t len) {
    std::ostringstream oss;
    oss << std::hex << std::setfill('0');
    for (size_t i = 0; i < len; ++i) {
        oss << std::setw(2) << static_cast<unsigned>(data[i]);
    }
    return oss.str();
}

std::vector<uint8_t> HexToBytes(std::string_view hex) {
    std::vector<uint8_t> out;
    if (hex.size() % 2 != 0) {
        return out;
    }
    out.reserve(hex.size() / 2);
    for (size_t i = 0; i < hex.size(); i += 2) {
        auto nibble = [](char c) -> int {
            if (c >= '0' && c <= '9') return c - '0';
            if (c >= 'a' && c <= 'f') return c - 'a' + 10;
            if (c >= 'A' && c <= 'F') return c - 'A' + 10;
            return -1;
        };
        const int hi = nibble(hex[i]);
        const int lo = nibble(hex[i + 1]);
        if (hi < 0 || lo < 0) return {};
        out.push_back(static_cast<uint8_t>((hi << 4) | lo));
    }
    return out;
}

bool ConstantTimeEqual(std::string_view a, std::string_view b) noexcept {
    if (a.size() != b.size()) return false;
    unsigned char diff = 0;
    for (size_t i = 0; i < a.size(); ++i) {
        diff |= static_cast<unsigned char>(a[i]) ^ static_cast<unsigned char>(b[i]);
    }
    return diff == 0;
}

int64_t UnixNow() {
    return std::chrono::duration_cast<std::chrono::seconds>(
               std::chrono::system_clock::now().time_since_epoch())
        .count();
}

}  // namespace

UserStore::UserStore(nethub::core::Database& db) : db_(db) {}

std::string UserStore::GenerateSaltHex(size_t bytes) {
    std::vector<uint8_t> buf(bytes);
    const NTSTATUS status =
        BCryptGenRandom(nullptr, buf.data(), static_cast<ULONG>(buf.size()),
                        BCRYPT_USE_SYSTEM_PREFERRED_RNG);
    if (status != 0) {
        throw std::runtime_error("BCryptGenRandom failed");
    }
    return BytesToHex(buf.data(), buf.size());
}

std::string UserStore::HashPasswordPbkdf2(std::string_view password, std::string_view salt_hex) {
    BCRYPT_ALG_HANDLE raw_alg = nullptr;
    if (BCryptOpenAlgorithmProvider(&raw_alg, BCRYPT_SHA256_ALGORITHM, nullptr,
                                    BCRYPT_ALG_HANDLE_HMAC_FLAG) != 0) {
        throw std::runtime_error("BCryptOpenAlgorithmProvider failed");
    }
    UniqueAlg alg(raw_alg);

    std::vector<uint8_t> salt = HexToBytes(salt_hex);
    if (salt.empty()) {
        salt.assign(salt_hex.begin(), salt_hex.end());
    }

    std::array<uint8_t, kDerivedKeyBytes> key{};
    const NTSTATUS status = BCryptDeriveKeyPBKDF2(
        alg.get(),
        reinterpret_cast<PUCHAR>(const_cast<char*>(password.data())),
        static_cast<ULONG>(password.size()),
        salt.data(),
        static_cast<ULONG>(salt.size()),
        kPbkdf2Iterations,
        key.data(),
        static_cast<ULONG>(key.size()),
        0);
    if (status != 0) {
        throw std::runtime_error("BCryptDeriveKeyPBKDF2 failed");
    }
    return BytesToHex(key.data(), key.size());
}

bool UserStore::CreateUser(std::string_view username,
                           std::string_view password,
                           std::string_view root_path,
                           bool can_read,
                           bool can_write,
                           bool can_delete) {
    if (username.empty() || password.empty() || root_path.empty()) {
        return false;
    }
    const std::string salt = GenerateSaltHex();
    const std::string hash = HashPasswordPbkdf2(password, salt);
    try {
        auto stmt = db_.Prepare(R"SQL(
            INSERT INTO ftp_users (username, password_hash, salt, root_path, can_read, can_write, can_delete, enabled, created_at)
            VALUES (?, ?, ?, ?, ?, ?, ?, 1, ?);
        )SQL");
        stmt.BindText(1, username);
        stmt.BindText(2, hash);
        stmt.BindText(3, salt);
        stmt.BindText(4, root_path);
        stmt.BindInt(5, can_read ? 1 : 0);
        stmt.BindInt(6, can_write ? 1 : 0);
        stmt.BindInt(7, can_delete ? 1 : 0);
        stmt.BindInt64(8, UnixNow());
        stmt.Execute();
        return true;
    } catch (...) {
        return false;
    }
}

bool UserStore::UpdatePassword(std::string_view username, std::string_view new_password) {
    if (username.empty() || new_password.empty()) {
        return false;
    }
    const std::string salt = GenerateSaltHex();
    const std::string hash = HashPasswordPbkdf2(new_password, salt);
    auto stmt = db_.Prepare("UPDATE ftp_users SET password_hash = ?, salt = ? WHERE username = ?;");
    stmt.BindText(1, hash);
    stmt.BindText(2, salt);
    stmt.BindText(3, username);
    stmt.Execute();
    return true;
}

bool UserStore::UpdatePermissions(std::string_view username,
                                  std::string_view root_path,
                                  bool can_read,
                                  bool can_write,
                                  bool can_delete,
                                  bool enabled) {
    auto stmt = db_.Prepare(R"SQL(
        UPDATE ftp_users SET root_path = ?, can_read = ?, can_write = ?, can_delete = ?, enabled = ?
        WHERE username = ?;
    )SQL");
    stmt.BindText(1, root_path);
    stmt.BindInt(2, can_read ? 1 : 0);
    stmt.BindInt(3, can_write ? 1 : 0);
    stmt.BindInt(4, can_delete ? 1 : 0);
    stmt.BindInt(5, enabled ? 1 : 0);
    stmt.BindText(6, username);
    stmt.Execute();
    return true;
}

bool UserStore::DeleteUser(std::string_view username) {
    auto stmt = db_.Prepare("DELETE FROM ftp_users WHERE username = ?;");
    stmt.BindText(1, username);
    stmt.Execute();
    return true;
}

std::optional<FtpUser> UserStore::Authenticate(std::string_view username,
                                               std::string_view password) {
    auto stmt = db_.Prepare(R"SQL(
        SELECT id, username, password_hash, salt, root_path, can_read, can_write, can_delete, enabled, created_at
        FROM ftp_users WHERE username = ?;
    )SQL");
    stmt.BindText(1, username);
    if (!stmt.Step()) {
        return std::nullopt;
    }

    const bool enabled = stmt.ColumnInt(8) != 0;
    if (!enabled) {
        return std::nullopt;
    }

    const std::string expected_hash = stmt.ColumnText(2);
    const std::string salt = stmt.ColumnText(3);
    const std::string actual_hash = HashPasswordPbkdf2(password, salt);
    if (!ConstantTimeEqual(expected_hash, actual_hash)) {
        return std::nullopt;
    }

    FtpUser u;
    u.id = stmt.ColumnInt64(0);
    u.username = stmt.ColumnText(1);
    u.root_path = stmt.ColumnText(4);
    u.can_read = stmt.ColumnInt(5) != 0;
    u.can_write = stmt.ColumnInt(6) != 0;
    u.can_delete = stmt.ColumnInt(7) != 0;
    u.enabled = enabled;
    u.created_at = stmt.ColumnInt64(9);
    return u;
}

std::optional<FtpUser> UserStore::GetUser(std::string_view username) {
    auto stmt = db_.Prepare(R"SQL(
        SELECT id, username, root_path, can_read, can_write, can_delete, enabled, created_at
        FROM ftp_users WHERE username = ?;
    )SQL");
    stmt.BindText(1, username);
    if (!stmt.Step()) {
        return std::nullopt;
    }
    FtpUser u;
    u.id = stmt.ColumnInt64(0);
    u.username = stmt.ColumnText(1);
    u.root_path = stmt.ColumnText(2);
    u.can_read = stmt.ColumnInt(3) != 0;
    u.can_write = stmt.ColumnInt(4) != 0;
    u.can_delete = stmt.ColumnInt(5) != 0;
    u.enabled = stmt.ColumnInt(6) != 0;
    u.created_at = stmt.ColumnInt64(7);
    return u;
}

std::vector<FtpUser> UserStore::ListUsers() {
    std::vector<FtpUser> users;
    auto stmt = db_.Prepare(R"SQL(
        SELECT id, username, root_path, can_read, can_write, can_delete, enabled, created_at
        FROM ftp_users ORDER BY username ASC;
    )SQL");
    while (stmt.Step()) {
        FtpUser u;
        u.id = stmt.ColumnInt64(0);
        u.username = stmt.ColumnText(1);
        u.root_path = stmt.ColumnText(2);
        u.can_read = stmt.ColumnInt(3) != 0;
        u.can_write = stmt.ColumnInt(4) != 0;
        u.can_delete = stmt.ColumnInt(5) != 0;
        u.enabled = stmt.ColumnInt(6) != 0;
        u.created_at = stmt.ColumnInt64(7);
        users.push_back(std::move(u));
    }
    return users;
}

void UserStore::RecordTransfer(std::string_view username,
                               std::string_view action,
                               std::string_view remote_path,
                               uint64_t bytes,
                               bool success) {
    auto stmt = db_.Prepare(R"SQL(
        INSERT INTO transfer_log (username, action, remote_path, bytes, success, created_at)
        VALUES (?, ?, ?, ?, ?, ?);
    )SQL");
    stmt.BindText(1, username);
    stmt.BindText(2, action);
    stmt.BindText(3, remote_path);
    stmt.BindInt64(4, static_cast<int64_t>(bytes));
    stmt.BindInt(5, success ? 1 : 0);
    stmt.BindInt64(6, UnixNow());
    stmt.Execute();
}

std::vector<TransferLogEntry> UserStore::ListTransferLogs(int limit) {
    std::vector<TransferLogEntry> logs;
    auto stmt = db_.Prepare(R"SQL(
        SELECT id, username, action, remote_path, bytes, success, created_at
        FROM transfer_log ORDER BY id DESC LIMIT ?;
    )SQL");
    stmt.BindInt(1, limit);
    while (stmt.Step()) {
        TransferLogEntry e;
        e.id = stmt.ColumnInt64(0);
        e.username = stmt.ColumnText(1);
        e.action = stmt.ColumnText(2);
        e.remote_path = stmt.ColumnText(3);
        e.bytes = static_cast<uint64_t>(stmt.ColumnInt64(4));
        e.success = stmt.ColumnInt(5) != 0;
        e.created_at = stmt.ColumnInt64(6);
        logs.push_back(std::move(e));
    }
    return logs;
}

void UserStore::PruneOldTransferLogs(int retention_days) {
    if (retention_days <= 0) return;
    const int64_t cutoff = UnixNow() - (static_cast<int64_t>(retention_days) * 86400LL);
    auto stmt = db_.Prepare("DELETE FROM transfer_log WHERE created_at < ?;");
    stmt.BindInt64(1, cutoff);
    stmt.Execute();
}

}  // namespace nethub::ftp
