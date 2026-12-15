#include <gtest/gtest.h>

#include "nethub/platform/PipeServer.hpp"
#include "nethub/platform/SingleInstance.hpp"

#include <chrono>
#include <string>
#include <thread>

namespace {

TEST(PlatformPipeServerTest, ForwardsPayloadToPipeServer) {
    nethub::platform::PipeServer server(L"\\\\.\\pipe\\NetHub_Ipc");
    ASSERT_TRUE(server.Start([](std::string_view req) -> std::string {
        if (req.find("ping") != std::string_view::npos) {
            return R"({"ok":true,"appRunning":true})";
        }
        return R"({"ok":false})";
    }));

    // Give the pipe thread a brief moment to call CreateNamedPipeW
    std::this_thread::sleep_for(std::chrono::milliseconds(50));

    std::string resp;
    ASSERT_TRUE(nethub::platform::SingleInstance::ForwardPayloadToPrimary(
        R"({"type":"ping"})", resp));
    EXPECT_NE(resp.find("\"appRunning\":true"), std::string::npos);

    server.Stop();
}

TEST(PlatformSingleInstanceTest, AcquiresUniqueMutex) {
    nethub::platform::SingleInstance inst1(L"NetHub_Test_Mutex_Unique_12345");
    nethub::platform::SingleInstance inst2(L"NetHub_Test_Mutex_Unique_12345");
    EXPECT_TRUE(inst1.TryAcquirePrimary());
    EXPECT_FALSE(inst2.TryAcquirePrimary());
}

}  // namespace
