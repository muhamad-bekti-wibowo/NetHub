#pragma once

#include "nethub/core/Database.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace nethub::ftp {

struct FtpUser {
    int64_t id{0};
    std::string username;
    std::string root_path;
    bool can_read{true};
    bool can_write{false};
    bool can_delete{false};
    bool enabled{true};
    int64_t created_at{0};
};

struct TransferLogEntry {
    int64_t id{0};
    std::string username;
    std::string action;
    std::string remote_path;
    uint64_t bytes{0};
    bool success{true};
    int64_t created_at{0};
};

class UserStore {
public:
    explicit UserStore(nethub::core::Database& db);

    bool CreateUser(std::string_view username,
                    std::string_view password,
                    std::string_view root_path,
                    bool can_read,
                    bool can_write,
                    bool can_delete);

    bool UpdatePassword(std::string_view username, std::string_view new_password);
    bool UpdatePermissions(std::string_view username,
                           std::string_view root_path,
                           bool can_read,
                           bool can_write,
                           bool can_delete,
                           bool enabled);
    bool DeleteUser(std::string_view username);

    [[nodiscard]] std::optional<FtpUser> Authenticate(std::string_view username,
                                                      std::string_view password);
    [[nodiscard]] std::optional<FtpUser> GetUser(std::string_view username);
    [[nodiscard]] std::vector<FtpUser> ListUsers();

    void RecordTransfer(std::string_view username,
                        std::string_view action,
                        std::string_view remote_path,
                        uint64_t bytes,
                        bool success);
    [[nodiscard]] std::vector<TransferLogEntry> ListTransferLogs(int limit = 200);
    void PruneOldTransferLogs(int retention_days = 30);

    [[nodiscard]] static std::string HashPasswordPbkdf2(std::string_view password,
                                                        std::string_view salt_hex);
    [[nodiscard]] static std::string GenerateSaltHex(size_t bytes = 16);

private:
    nethub::core::Database& db_;
};

}  // namespace nethub::ftp
