#include "../FtpSessionImpl.hpp"
#include "nethub/ftp/SocketWait.hpp"

#include <array>
#include <charconv>
#include <fstream>

namespace nethub::ftp {

bool FtpSession::HandleTransferCommand(const ParsedCommand& cmd) {
    if (cmd.verb == "PASV") {
        const auto port_opt = data_channel_.OpenPassive(config_.bind_ip);
        if (!port_opt) {
            SendLine("425 Tidak bisa membuka port pasif.");
            return true;
        }
        const std::string addr = DataChannel::FormatPasvAddress(AdvertiseIp(), *port_opt);
        SendLine("227 Entering Passive Mode (" + addr + ").");
        return true;
    }

    if (cmd.verb == "EPSV") {
        const auto port_opt = data_channel_.OpenPassive(config_.bind_ip);
        if (!port_opt) {
            SendLine("425 Tidak bisa membuka port pasif.");
            return true;
        }
        SendLine("229 Entering Extended Passive Mode (|||" + std::to_string(*port_opt) + "|)");
        return true;
    }

    if (cmd.verb == "PORT") {
        if (data_channel_.ConfigurePort(cmd.arg) && data_channel_.ActiveIp() == client_ip_ &&
            data_channel_.ActivePort() >= 1024) {
            SendLine("200 PORT command berhasil.");
        } else {
            data_channel_.Close();
            SendLine("500 Argumen PORT tidak valid.");
        }
        return true;
    }

    if (cmd.verb == "EPRT") {
        if (data_channel_.ConfigureEprt(cmd.arg) && data_channel_.ActiveIp() == client_ip_ &&
            data_channel_.ActivePort() >= 1024) {
            SendLine("200 EPRT command berhasil.");
        } else {
            data_channel_.Close();
            SendLine("500 Argumen EPRT tidak valid.");
        }
        return true;
    }

    if (cmd.verb == "REST") {
        uint64_t offset = 0;
        const auto [ptr, ec] =
            std::from_chars(cmd.arg.data(), cmd.arg.data() + cmd.arg.size(), offset);
        if (ec != std::errc{} || ptr != cmd.arg.data() + cmd.arg.size()) {
            SendLine("501 Invalid restart offset.");
            return true;
        }
        restart_offset_ = offset;
        SendLine("350 Restarting at " + std::to_string(offset) + ".");
        return true;
    }

    if (cmd.verb == "RETR") {
        if (!user_.can_read) {
            SendLine("553 Tidak ada izin.");
            return true;
        }

        std::filesystem::path fp;
        std::string vpath;
        {
            std::scoped_lock lock(state_mutex_);
            if (!vfs_) {
                SendLine("550 File tidak ditemukan.");
                return true;
            }
            auto resolved = vfs_->Resolve(current_dir_, cmd.arg);
            std::error_code ec;
            if (!resolved || !std::filesystem::exists(*resolved, ec) ||
                std::filesystem::is_directory(*resolved, ec)) {
                SendLine("550 File tidak ditemukan.");
                return true;
            }
            fp = *resolved;
            vpath = VirtualFs::NormalizeVirtualPath(current_dir_, cmd.arg);
        }

        const uint64_t start_offset = restart_offset_;
        restart_offset_ = 0;

        SendLine("150 Membuka koneksi data untuk " + cmd.arg + ".");
        std::error_code ec;
        auto data_sock = data_channel_.OpenConnection(ec, client_ip_, closed_);
        if (!data_sock) {
            data_channel_.Close();
            SendLine("425 Tidak bisa membuka koneksi data.");
            return true;
        }

        std::ifstream ifs(fp, std::ios::binary);
        if (!ifs.is_open()) {
            data_sock->close(ec);
            data_channel_.Close();
            SendLine("550 Gagal membuka file.");
            return true;
        }

        if (start_offset > 0) {
            ifs.seekg(static_cast<std::streamoff>(start_offset), std::ios::beg);
        }

        std::array<char, 65536> buf{};
        uint64_t sent_bytes = 0;
        bool ok = true;
        while (ifs.good()) {
            ifs.read(buf.data(), static_cast<std::streamsize>(buf.size()));
            const std::streamsize n = ifs.gcount();
            if (n <= 0) break;
            if (!WaitSocket(data_sock->native_handle(), true, std::chrono::seconds(60), closed_)) {
                ok = false;
                break;
            }
            asio::write(*data_sock, asio::buffer(buf.data(), static_cast<size_t>(n)), ec);
            if (ec) {
                ok = false;
                break;
            }
            sent_bytes += static_cast<uint64_t>(n);
        }

        data_sock->close(ec);
        data_channel_.Close();

        server_.users_.RecordTransfer(user_.username, "RETR", vpath, sent_bytes, ok);
        server_.event_bus_.Publish(nethub::core::FtpTransferEvent{
            user_.username, "RETR", vpath, sent_bytes, ok});

        SendLine(ok ? "226 Transfer selesai." : "426 Transfer dibatalkan.");
        return true;
    }

    if (cmd.verb == "STOR" || cmd.verb == "APPE") {
        if (!user_.can_write) {
            SendLine("553 Tidak ada izin.");
            return true;
        }

        std::filesystem::path fp;
        std::string vpath;
        {
            std::scoped_lock lock(state_mutex_);
            if (!vfs_) {
                SendLine("553 Tidak ada izin.");
                return true;
            }
            auto resolved = vfs_->Resolve(current_dir_, cmd.arg);
            if (!resolved) {
                SendLine("553 Tidak ada izin.");
                return true;
            }
            fp = *resolved;
            vpath = VirtualFs::NormalizeVirtualPath(current_dir_, cmd.arg);
        }

        const uint64_t start_offset = restart_offset_;
        restart_offset_ = 0;

        SendLine("150 Membuka koneksi data.");
        std::error_code ec;
        auto data_sock = data_channel_.OpenConnection(ec, client_ip_, closed_);
        if (!data_sock) {
            data_channel_.Close();
            SendLine("425 Tidak bisa membuka koneksi data.");
            return true;
        }

        std::ios::openmode mode = std::ios::binary | std::ios::out;
        if (cmd.verb == "APPE") {
            mode |= std::ios::app;
        } else if (start_offset > 0) {
            mode |= std::ios::in;
        } else {
            mode |= std::ios::trunc;
        }

        std::ofstream ofs(fp, mode);
        if (!ofs.is_open() && start_offset > 0) {
            ofs.open(fp, std::ios::binary | std::ios::out | std::ios::trunc);
        }
        if (!ofs.is_open()) {
            data_sock->close(ec);
            data_channel_.Close();
            SendLine("550 Gagal membuka file untuk menulis.");
            return true;
        }

        if (cmd.verb == "STOR" && start_offset > 0) {
            ofs.seekp(static_cast<std::streamoff>(start_offset), std::ios::beg);
        }

        std::array<char, 65536> buf{};
        uint64_t recv_bytes = 0;
        bool ok = true;
        for (;;) {
            if (!WaitSocket(data_sock->native_handle(), false, std::chrono::seconds(60), closed_)) {
                ok = false;
                break;
            }
            const size_t n = data_sock->read_some(asio::buffer(buf), ec);
            if (n > 0) {
                ofs.write(buf.data(), static_cast<std::streamsize>(n));
                if (!ofs.good()) {
                    ok = false;
                    break;
                }
                recv_bytes += n;
            }
            if (ec == asio::error::eof) {
                break;
            }
            if (ec) {
                ok = false;
                break;
            }
        }
        ofs.flush();
        ofs.close();

        data_sock->close(ec);
        data_channel_.Close();

        server_.users_.RecordTransfer(user_.username, cmd.verb, vpath, recv_bytes, ok);
        server_.event_bus_.Publish(nethub::core::FtpTransferEvent{
            user_.username, cmd.verb, vpath, recv_bytes, ok});

        if (ok) {
            SendLine(cmd.verb == "APPE" ? "226 Append selesai." : "226 Upload selesai.");
        } else {
            SendLine("426 Transfer dibatalkan.");
        }
        return true;
    }

    return false;
}

}  // namespace nethub::ftp
