#pragma once

#include <chrono>
#include <cstdint>
#include <mutex>

namespace nethub::download {

class TokenBucketRateLimiter {
public:
    explicit TokenBucketRateLimiter(uint64_t bytes_per_second = 0);

    void SetLimitBytesPerSec(uint64_t bytes_per_second);
    [[nodiscard]] uint64_t LimitBytesPerSec() const noexcept;

    // Returns how many bytes out of `requested` are allowed right now.
    // Returns `requested` immediately when limit == 0 (unlimited).
    [[nodiscard]] uint64_t TryConsume(uint64_t requested);

    // For data that cannot be split: check Ready(), then Charge() the whole block.
    // The balance may go negative and is paid back before the next block.
    [[nodiscard]] bool Ready();
    void Charge(uint64_t bytes);

private:
    void RefillLocked(std::chrono::steady_clock::time_point now);

    mutable std::mutex mutex_;
    uint64_t rate_bps_{0};
    double tokens_{0.0};
    double capacity_{0.0};
    std::chrono::steady_clock::time_point last_refill_;
};

}  // namespace nethub::download
