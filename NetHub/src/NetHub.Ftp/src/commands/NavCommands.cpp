#include "../FtpSessionImpl.hpp"

#include <sstream>

namespace nethub::ftp {

bool FtpSession::HandleNavCommand(const ParsedCommand& cmd) {
    if (cmd.verb == "PWD" || cmd.verb == "XPWD") {
        std::scoped_lock lock(state_mutex_);
        SendLine("257 \"" + current_dir_ + "\" adalah direktori saat ini.");
        return true;
    }

    if (cmd.verb == "CWD" || cmd.verb == "XCWD") {
        std::scoped_lock lock(state_mutex_);
        if (!vfs_) {
            SendLine("550 Direktori tidak ditemukan.");
            return true;
        }
        const auto resolved = vfs_->Resolve(current_dir_, cmd.arg);
        std::error_code ec;
        if (resolved && std::filesystem::exists(*resolved, ec) &&
            std::filesystem::is_directory(*resolved, ec)) {
            current_dir_ = VirtualFs::NormalizeVirtualPath(current_dir_, cmd.arg);
            SendLine("250 Direktori diganti ke \"" + current_dir_ + "\".");
        } else {
            SendLine("550 Direktori tidak ditemukan.");
        }
        return true;
    }

    if (cmd.verb == "CDUP") {
        std::scoped_lock lock(state_mutex_);
        current_dir_ = VirtualFs::NormalizeVirtualPath(current_dir_, "..");
        SendLine("200 OK.");
        return true;
    }

    if (cmd.verb == "LIST" || cmd.verb == "NLST" || cmd.verb == "MLSD") {
        if (!user_.can_read) {
            SendLine("553 Tidak ada izin.");
            return true;
        }

        std::filesystem::path target_dir;
        {
            std::scoped_lock lock(state_mutex_);
            if (!vfs_) {
                SendLine("550 Direktori tidak ditemukan.");
                return true;
            }
            const std::string_view arg_view =
                (cmd.arg.empty() || cmd.arg.front() == '-') ? std::string_view{} : std::string_view(cmd.arg);
            auto resolved = vfs_->Resolve(current_dir_, arg_view);
            std::error_code ec;
            if (!resolved || !std::filesystem::exists(*resolved, ec) ||
                !std::filesystem::is_directory(*resolved, ec)) {
                SendLine("550 Direktori tidak ditemukan.");
                return true;
            }
            target_dir = *resolved;
        }

        SendLine("150 Membuka koneksi data untuk daftar direktori.");
        std::error_code ec;
        auto data_sock = data_channel_.OpenConnection(ec, client_ip_, closed_);
        if (!data_sock) {
            data_channel_.Close();
            SendLine("425 Tidak bisa membuka koneksi data.");
            return true;
        }

        const auto entries = vfs_->ListDirectory(target_dir);
        std::ostringstream payload;
        for (const auto& entry : entries) {
            if (cmd.verb == "NLST") {
                payload << entry.name << "\r\n";
            } else if (cmd.verb == "MLSD") {
                payload << VirtualFs::FormatMlsdEntry(entry, true) << "\r\n";
            } else {
                payload << VirtualFs::FormatUnixListLine(entry) << "\r\n";
            }
        }

        const std::string body = payload.str();
        if (!body.empty()) {
            asio::write(*data_sock, asio::buffer(body), ec);
        }
        data_sock->close(ec);
        data_channel_.Close();
        SendLine("226 Transfer selesai.");
        return true;
    }

    if (cmd.verb == "MLST") {
        if (!user_.can_read) {
            SendLine("553 Tidak ada izin.");
            return true;
        }
        std::scoped_lock lock(state_mutex_);
        if (!vfs_) {
            SendLine("550 File tidak ditemukan.");
            return true;
        }
        auto resolved = vfs_->Resolve(current_dir_, cmd.arg);
        if (!resolved) {
            SendLine("550 File tidak ditemukan.");
            return true;
        }
        auto entry = vfs_->Stat(*resolved);
        if (!entry) {
            SendLine("550 File tidak ditemukan.");
            return true;
        }
        SendLine("250-Listing\r\n " + VirtualFs::FormatMlsdEntry(*entry, true) + "\r\n250 End");
        return true;
    }

    return false;
}

}  // namespace nethub::ftp
