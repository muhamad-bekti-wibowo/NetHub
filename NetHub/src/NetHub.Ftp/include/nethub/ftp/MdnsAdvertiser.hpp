#pragma once

#include <asio.hpp>
#include <atomic>
#include <cstdint>
#include <string>
#include <string_view>
#include <thread>

namespace nethub::ftp {

class MdnsAdvertiser {
public:
    MdnsAdvertiser() = default;
    ~MdnsAdvertiser();

    MdnsAdvertiser(const MdnsAdvertiser&) = delete;
    MdnsAdvertiser& operator=(const MdnsAdvertiser&) = delete;

    [[nodiscard]] static bool IsValidInstanceName(std::string_view name);

    bool Start(std::string_view instance_name, uint16_t port, std::string_view ip_address);
    void Stop();
    [[nodiscard]] bool IsRunning() const noexcept { return running_.load(); }

private:
    void RunLoop();
    void SendAnnouncement(uint32_t ttl);

    std::atomic<bool> running_{false};
    std::string instance_name_;
    uint16_t port_{2121};
    std::string ip_address_;

    asio::io_context io_;
    std::unique_ptr<asio::ip::udp::socket> socket_;
    std::thread thread_;
};

}  // namespace nethub::ftp
