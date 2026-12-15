#pragma once

#include <memory>
#include <string>
#include <string_view>

namespace nethub::hotspot {

class WifiDirectAp {
public:
    WifiDirectAp();
    ~WifiDirectAp();

    WifiDirectAp(const WifiDirectAp&) = delete;
    WifiDirectAp& operator=(const WifiDirectAp&) = delete;

    bool Start(std::string_view ssid, std::string_view passphrase, std::string& out_error);
    void Stop();
    [[nodiscard]] bool IsActive() const noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace nethub::hotspot
