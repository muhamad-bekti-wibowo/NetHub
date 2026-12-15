#pragma once

#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <unordered_map>
#include <variant>
#include <vector>

namespace nethub::core {

struct DownloadProgressEvent {
    int64_t download_id{0};
    uint64_t downloaded_bytes{0};
    uint64_t total_bytes{0};
    double speed_bps{0.0};
    uint32_t active_segments{0};
};

struct DownloadStatusChangedEvent {
    int64_t download_id{0};
    std::string status;
    std::string message;
};

struct FtpStatusEvent {
    bool running{false};
    uint16_t port{0};
    std::string bind_ip;
    std::string message;
};

struct FtpTransferEvent {
    std::string username;
    std::string action;
    std::string remote_path;
    uint64_t bytes{0};
    bool success{true};
};

struct HotspotStatusEvent {
    bool active{false};
    std::string mode;
    std::string ssid;
    std::string ip_address;
    std::string message;
};

struct HotspotClientEvent {
    uint32_t client_count{0};
};

struct LogEvent {
    int level{1};
    std::string component;
    std::string message;
};

using NetHubEvent = std::variant<
    DownloadProgressEvent,
    DownloadStatusChangedEvent,
    FtpStatusEvent,
    FtpTransferEvent,
    HotspotStatusEvent,
    HotspotClientEvent,
    LogEvent>;

class EventBus {
public:
    using SubscriptionId = uint64_t;
    using Handler = std::function<void(const NetHubEvent&)>;

    SubscriptionId Subscribe(Handler handler) {
        std::scoped_lock lock(mutex_);
        SubscriptionId id = ++next_id_;
        subscribers_.emplace(id, std::move(handler));
        return id;
    }

    void Unsubscribe(SubscriptionId id) {
        std::scoped_lock lock(mutex_);
        subscribers_.erase(id);
    }

    void Publish(const NetHubEvent& event) const {
        std::vector<Handler> snapshot;
        {
            std::scoped_lock lock(mutex_);
            snapshot.reserve(subscribers_.size());
            for (const auto& [_, fn] : subscribers_) {
                snapshot.push_back(fn);
            }
        }
        for (const auto& fn : snapshot) {
            if (fn) fn(event);
        }
    }

private:
    mutable std::mutex mutex_;
    SubscriptionId next_id_{0};
    std::unordered_map<SubscriptionId, Handler> subscribers_;
};

}  // namespace nethub::core
