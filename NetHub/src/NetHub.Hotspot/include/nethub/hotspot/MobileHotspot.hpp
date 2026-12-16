#pragma once

#include <cstdint>
#include <string>
#include <string_view>

namespace nethub::hotspot {

class MobileHotspot {
public:
    MobileHotspot() = default;
    ~MobileHotspot();

    // band: 0=Auto, 1=2.4 GHz, 2=5 GHz, 3=6 GHz.
    bool Start(std::string_view ssid, std::string_view passphrase, int band, std::string& out_error);
    // Bitmask band yang didukung adapter: bit1=2.4, bit2=5, bit3=6 GHz (bit0=Auto selalu).
    [[nodiscard]] static uint32_t SupportedBandMask();
    void Stop();
    [[nodiscard]] bool IsActive() const;
    [[nodiscard]] uint32_t ClientCount() const;
};

}  // namespace nethub::hotspot
