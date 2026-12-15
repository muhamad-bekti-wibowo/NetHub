#pragma once

#include <asio.hpp>
#include <atomic>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

namespace nethub::ftp {

enum class DataMode {
    None,
    Passive,
    Active,
};

class DataChannel {
public:
    DataChannel(asio::io_context& io, uint16_t passive_start, uint16_t passive_end);

    // Opens a passive listening socket in [passive_start_, passive_end_] (or ephemeral if 0).
    // Returns bound port on success.
    std::optional<uint16_t> OpenPassive(const std::string& bind_ip);

    // Parses PORT a,b,c,d,p1,p2 and configures active target.
    bool ConfigurePort(std::string_view arg);

    // Parses EPRT |proto|ip|port| and configures active target.
    bool ConfigureEprt(std::string_view arg);

    // Opens the data TCP socket (accepts passive or connects active).
    // Passive connections are only accepted from `client_ip`.
    std::unique_ptr<asio::ip::tcp::socket> OpenConnection(std::error_code& ec,
                                                          const std::string& client_ip,
                                                          const std::atomic<bool>& abort);
    [[nodiscard]] const std::string& ActiveIp() const noexcept { return active_ip_; }
    [[nodiscard]] uint16_t ActivePort() const noexcept { return active_port_; }

    void Close();

    [[nodiscard]] DataMode Mode() const noexcept { return mode_; }
    [[nodiscard]] static std::string FormatPasvAddress(std::string_view ip, uint16_t port);

private:
    asio::io_context& io_;
    uint16_t passive_start_;
    uint16_t passive_end_;
    DataMode mode_{DataMode::None};
    std::unique_ptr<asio::ip::tcp::acceptor> acceptor_;
    std::string active_ip_;
    uint16_t active_port_{0};
};

}  // namespace nethub::ftp
