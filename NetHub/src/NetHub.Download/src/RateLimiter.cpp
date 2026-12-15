#include "nethub/download/RateLimiter.hpp"

#include <algorithm>

namespace nethub::download {

TokenBucketRateLimiter::TokenBucketRateLimiter(uint64_t bytes_per_second)
    : rate_bps_(bytes_per_second),
      tokens_(static_cast<double>(bytes_per_second)),
      capacity_(static_cast<double>(bytes_per_second)),
      last_refill_(std::chrono::steady_clock::now()) {}

void TokenBucketRateLimiter::SetLimitBytesPerSec(uint64_t bytes_per_second) {
    std::scoped_lock lock(mutex_);
    rate_bps_ = bytes_per_second;
    capacity_ = static_cast<double>(bytes_per_second);
    tokens_ = std::min(tokens_, capacity_);
    if (rate_bps_ > 0 && tokens_ <= 0.0) {
        tokens_ = std::min(capacity_, static_cast<double>(rate_bps_) * 0.25);
    }
    last_refill_ = std::chrono::steady_clock::now();
}

uint64_t TokenBucketRateLimiter::LimitBytesPerSec() const noexcept {
    std::scoped_lock lock(mutex_);
    return rate_bps_;
}

uint64_t TokenBucketRateLimiter::TryConsume(uint64_t requested) {
    if (requested == 0) {
        return 0;
    }
    std::scoped_lock lock(mutex_);
    if (rate_bps_ == 0) {
        return requested;
    }

    const auto now = std::chrono::steady_clock::now();
    RefillLocked(now);

    if (tokens_ < 1.0) {
        return 0;
    }
    const double grant = std::min(tokens_, static_cast<double>(requested));
    tokens_ -= grant;
    return static_cast<uint64_t>(grant);
}

bool TokenBucketRateLimiter::Ready() {
    std::scoped_lock lock(mutex_);
    if (rate_bps_ == 0) return true;
    RefillLocked(std::chrono::steady_clock::now());
    return tokens_ >= 1.0;
}

void TokenBucketRateLimiter::Charge(uint64_t bytes) {
    std::scoped_lock lock(mutex_);
    if (rate_bps_ != 0) tokens_ -= static_cast<double>(bytes);
}

void TokenBucketRateLimiter::RefillLocked(std::chrono::steady_clock::time_point now) {
    const double elapsed =
        std::chrono::duration<double>(now - last_refill_).count();
    if (elapsed > 0.0) {
        tokens_ = std::min(capacity_, tokens_ + elapsed * static_cast<double>(rate_bps_));
        last_refill_ = now;
    }
}

}  // namespace nethub::download
