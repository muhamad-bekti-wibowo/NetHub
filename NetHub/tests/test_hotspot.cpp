#include <gtest/gtest.h>

#include "nethub/hotspot/CapabilityCheck.hpp"
#include "nethub/hotspot/ClientMonitor.hpp"
#include "nethub/hotspot/QrBuilder.hpp"

namespace {

TEST(HotspotQrBuilderTest, EscapesWifiAndFormatsFtpPayload) {
    using nethub::hotspot::QrBuilder;

    const std::string wifi = QrBuilder::FormatWifiPayload("Net;Hub", "pass:123\\4");
    EXPECT_EQ(wifi, "WIFI:T:WPA;S:Net\\;Hub;P:pass\\:123\\\\4;;");

    const std::string ftp = QrBuilder::FormatFtpPayload("192.168.137.1", 2121);
    EXPECT_EQ(ftp, "ftp://192.168.137.1:2121");

    const auto mat = QrBuilder::EncodeMatrix(wifi);
    EXPECT_GT(mat.size, 20);
    EXPECT_EQ(mat.modules.size(), static_cast<size_t>(mat.size * mat.size));

    const std::string svg = QrBuilder::ToSvg(mat);
    EXPECT_NE(svg.find("<svg "), std::string::npos);
}

TEST(HotspotCapabilityCheckTest, ProbeRunsSafely) {
    const auto caps = nethub::hotspot::CapabilityCheck::Probe();
    EXPECT_FALSE(caps.diagnostic_message.empty());
}

}  // namespace
