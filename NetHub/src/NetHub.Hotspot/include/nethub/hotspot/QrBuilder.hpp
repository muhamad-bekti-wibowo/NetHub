#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace nethub::hotspot {

struct QrMatrix {
    int size{0};
    std::vector<uint8_t> modules;  // 1 = dark, 0 = light, row-major size*size
};

class QrBuilder {
public:
    [[nodiscard]] static std::string FormatWifiPayload(std::string_view ssid,
                                                         std::string_view password,
                                                         std::string_view auth_type = "WPA");

    [[nodiscard]] static std::string FormatFtpPayload(std::string_view ip, uint16_t port);

    [[nodiscard]] static QrMatrix EncodeMatrix(std::string_view payload);
    [[nodiscard]] static std::string ToSvg(const QrMatrix& matrix, int border = 2);
};

}  // namespace nethub::hotspot
