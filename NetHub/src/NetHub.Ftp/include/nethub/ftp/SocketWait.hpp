#pragma once

#include <asio.hpp>
#include <atomic>
#include <chrono>

namespace nethub::ftp {

// Waits until the socket is readable (or writable). Returns false on timeout,
// error, or when `abort` is set, so a blocked session can always be stopped.
inline bool WaitSocket(asio::detail::socket_type socket,
                       bool for_write,
                       std::chrono::seconds timeout,
                       const std::atomic<bool>& abort) {
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    while (!abort && std::chrono::steady_clock::now() < deadline) {
        fd_set set;
        FD_ZERO(&set);
        FD_SET(socket, &set);
        timeval step{0, 100'000};
        const int rc = ::select(0, for_write ? nullptr : &set, for_write ? &set : nullptr,
                                nullptr, &step);
        if (rc > 0) return true;
        if (rc < 0) return false;
    }
    return false;
}

}  // namespace nethub::ftp
