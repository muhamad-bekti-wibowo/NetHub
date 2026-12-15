#pragma once

#include <string>
#include <string_view>

namespace nethub::hotspot {

class MobileHotspot {
public:
    MobileHotspot() = default;
    ~MobileHotspot();

    bool Start(std::string_view ssid, std::string_view passphrase, std::string& out_error);
    void Stop();
    [[nodiscard]] bool IsActive() const;
    [[nodiscard]] uint32_t ClientCount() const;
};

}  // namespace nethub::hotspot
