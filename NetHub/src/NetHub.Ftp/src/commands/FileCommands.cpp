#include "../FtpSessionImpl.hpp"
#include "nethub/core/PathUtils.hpp"

namespace nethub::ftp {

bool FtpSession::HandleFileCommand(const ParsedCommand& cmd) {
    if (cmd.verb == "SIZE") {
        if (!user_.can_read) {
            SendLine("553 Tidak ada izin.");
            return true;
        }
        std::scoped_lock lock(state_mutex_);
        auto resolved = vfs_ ? vfs_->Resolve(current_dir_, cmd.arg) : std::nullopt;
        auto st = resolved ? vfs_->Stat(*resolved) : std::nullopt;
        if (st && !st->is_directory) {
            SendLine("213 " + std::to_string(st->size));
        } else {
            SendLine("550 File tidak ditemukan.");
        }
        return true;
    }

    if (cmd.verb == "MDTM") {
        if (!user_.can_read) {
            SendLine("553 Tidak ada izin.");
            return true;
        }
        std::scoped_lock lock(state_mutex_);
        auto resolved = vfs_ ? vfs_->Resolve(current_dir_, cmd.arg) : std::nullopt;
        auto st = resolved ? vfs_->Stat(*resolved) : std::nullopt;
        if (st && !st->is_directory) {
            SendLine("213 " + VirtualFs::FormatMdtmTimestamp(st->mtime_utc_seconds));
        } else {
            SendLine("550 File tidak ditemukan.");
        }
        return true;
    }

    if (cmd.verb == "MKD" || cmd.verb == "XMKD") {
        if (!user_.can_write) {
            SendLine("553 Tidak ada izin.");
            return true;
        }
        std::scoped_lock lock(state_mutex_);
        auto resolved = vfs_ ? vfs_->Resolve(current_dir_, cmd.arg) : std::nullopt;
        if (!resolved) {
            SendLine("553 Tidak ada izin.");
            return true;
        }
        std::error_code ec;
        if (std::filesystem::create_directories(*resolved, ec) ||
            std::filesystem::is_directory(*resolved, ec)) {
            SendLine("257 \"" + cmd.arg + "\" dibuat.");
        } else {
            SendLine("550 Gagal membuat direktori.");
        }
        return true;
    }

    if (cmd.verb == "RMD" || cmd.verb == "XRMD") {
        if (!user_.can_delete) {
            SendLine("553 Tidak ada izin.");
            return true;
        }
        std::scoped_lock lock(state_mutex_);
        auto resolved = vfs_ ? vfs_->Resolve(current_dir_, cmd.arg) : std::nullopt;
        if (!resolved || VirtualFs::NormalizeVirtualPath(current_dir_, cmd.arg) == "/") {
            SendLine("553 Tidak ada izin.");
            return true;
        }
        std::error_code ec;
        if (std::filesystem::is_directory(*resolved, ec) &&
            std::filesystem::remove_all(*resolved, ec) > 0) {
            SendLine("250 Direktori dihapus.");
        } else {
            SendLine("550 Gagal menghapus direktori.");
        }
        return true;
    }

    if (cmd.verb == "DELE") {
        if (!user_.can_delete) {
            SendLine("553 Tidak ada izin.");
            return true;
        }
        std::scoped_lock lock(state_mutex_);
        auto resolved = vfs_ ? vfs_->Resolve(current_dir_, cmd.arg) : std::nullopt;
        if (!resolved) {
            SendLine("553 Tidak ada izin.");
            return true;
        }
        std::error_code ec;
        if (std::filesystem::is_regular_file(*resolved, ec) &&
            std::filesystem::remove(*resolved, ec)) {
            SendLine("250 File dihapus.");
        } else {
            SendLine("550 Gagal menghapus file.");
        }
        return true;
    }

    if (cmd.verb == "RNFR") {
        if (!user_.can_write) {
            SendLine("553 Tidak ada izin.");
            return true;
        }
        std::scoped_lock lock(state_mutex_);
        auto resolved = vfs_ ? vfs_->Resolve(current_dir_, cmd.arg) : std::nullopt;
        std::error_code ec;
        if (resolved && VirtualFs::NormalizeVirtualPath(current_dir_, cmd.arg) != "/" &&
            std::filesystem::exists(*resolved, ec)) {
            rename_from_ = nethub::core::PathToUtf8(*resolved);
            SendLine("350 Siap untuk rename.");
        } else {
            rename_from_.clear();
            SendLine("550 File tidak ditemukan.");
        }
        return true;
    }

    if (cmd.verb == "RNTO") {
        if (!user_.can_write) {
            SendLine("553 Tidak ada izin.");
            return true;
        }
        std::scoped_lock lock(state_mutex_);
        if (rename_from_.empty()) {
            SendLine("503 RNFR diperlukan dulu.");
            return true;
        }
        auto resolved = vfs_ ? vfs_->Resolve(current_dir_, cmd.arg) : std::nullopt;
        if (!resolved) {
            SendLine("553 Tidak ada izin.");
            return true;
        }
        std::error_code ec;
        std::filesystem::rename(nethub::core::Utf8ToPath(rename_from_), *resolved, ec);
        rename_from_.clear();
        SendLine(!ec ? "250 Rename berhasil." : "550 Rename gagal.");
        return true;
    }

    return false;
}

}  // namespace nethub::ftp
