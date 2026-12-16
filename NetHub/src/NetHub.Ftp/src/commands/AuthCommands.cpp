#include "../FtpSessionImpl.hpp"
#include "nethub/core/PathUtils.hpp"

#include <algorithm>
#include <cctype>

namespace nethub::ftp {

namespace {

bool EqualsIgnoreCase(std::string_view a, std::string_view b) noexcept {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(a[i])) !=
            std::tolower(static_cast<unsigned char>(b[i]))) {
            return false;
        }
    }
    return true;
}

}  // namespace

bool FtpSession::HandleAuthCommand(const ParsedCommand& cmd, bool& should_close) {
    if (cmd.verb == "QUIT") {
        SendLine("221 Sampai jumpa.");
        should_close = true;
        return true;
    }

    if (cmd.verb == "USER") {
        std::scoped_lock lock(state_mutex_);
        pending_user_ = cmd.arg;
        authenticated_ = false;
        is_anonymous_ = EqualsIgnoreCase(cmd.arg, "anonymous") || EqualsIgnoreCase(cmd.arg, "ftp");
        SendLine("331 Password required untuk " + cmd.arg + ".");
        return true;
    }

    if (cmd.verb == "PASS") {
        std::string user_name;
        bool anon = false;
        {
            std::scoped_lock lock(state_mutex_);
            user_name = pending_user_;
            anon = is_anonymous_;
        }

        if (anon && config_.allow_anonymous && !config_.anonymous_root.empty()) {
            std::scoped_lock lock(state_mutex_);
            authenticated_ = true;
            user_ = FtpUser{};
            user_.username = user_name.empty() ? "anonymous" : user_name;
            user_.root_path = config_.anonymous_root;
            user_.can_read = true;
            user_.can_write = false;
            user_.can_delete = false;
            user_.enabled = true;
            vfs_ = std::make_unique<VirtualFs>(nethub::core::Utf8ToPath(user_.root_path));
            current_dir_ = "/";
            SendLine("230 Login berhasil (anonymous).");
            return true;
        }

        if (auto auth_user = server_.users_.Authenticate(user_name, cmd.arg)) {
            std::scoped_lock lock(state_mutex_);
            authenticated_ = true;
            user_ = std::move(*auth_user);
            vfs_ = std::make_unique<VirtualFs>(nethub::core::Utf8ToPath(user_.root_path));
            current_dir_ = "/";
            server_.logger_.Info("FTP", "Login berhasil: '" + user_.username + "' dari " + client_ip_);
            SendLine("230 Login berhasil.");
            return true;
        }

        {
            // Alasan gagal dicatat di log supaya mudah dilacak (password tidak pernah dicatat).
            const auto known = server_.users_.GetUser(user_name);
            const char* why = !known ? "akun tidak ada" : (!known->enabled ? "akun nonaktif" : "password salah");
            server_.logger_.Warn("FTP", "Login gagal untuk '" + user_name + "' dari " + client_ip_ + ": " + why);
        }
        SendLine("530 Login gagal. Username atau password salah.");
        return true;
    }

    return false;
}

}  // namespace nethub::ftp
