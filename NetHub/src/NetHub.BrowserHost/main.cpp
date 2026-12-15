#include "nethub/platform/SingleInstance.hpp"

#include <Windows.h>
#include <fcntl.h>
#include <io.h>
#include <nlohmann/json.hpp>

#include <cstdint>
#include <iostream>
#include <string>
#include <vector>

namespace {

constexpr uint32_t kMaxMessageBytes = 1024U * 1024U;

bool ReadExact(std::istream& in, char* dst, size_t len) {
    in.read(dst, static_cast<std::streamsize>(len));
    return in.gcount() == static_cast<std::streamsize>(len);
}

void WriteNativeMessage(const nlohmann::json& msg) {
    const std::string body = msg.dump();
    const uint32_t len = static_cast<uint32_t>(body.size());
    std::cout.write(reinterpret_cast<const char*>(&len), sizeof(len));
    std::cout.write(body.data(), static_cast<std::streamsize>(body.size()));
    std::cout.flush();
}

}  // namespace

int main() {
    _setmode(_fileno(stdin), _O_BINARY);
    _setmode(_fileno(stdout), _O_BINARY);

    for (;;) {
        uint32_t len = 0;
        if (!ReadExact(std::cin, reinterpret_cast<char*>(&len), sizeof(len))) {
            break;
        }
        if (len == 0 || len > kMaxMessageBytes) {
            WriteNativeMessage({{"ok", false}, {"error", "Invalid message length"}});
            break;
        }

        std::string payload(len, '\0');
        if (!ReadExact(std::cin, payload.data(), len)) {
            break;
        }

        try {
            const auto req = nlohmann::json::parse(payload);
            const std::string type = req.value("type", "");

            std::string pipe_resp;
            const bool forwarded =
                nethub::platform::SingleInstance::ForwardPayloadToPrimary(payload, pipe_resp);

            if (type == "ping") {
                WriteNativeMessage({{"ok", true}, {"appRunning", forwarded}});
                continue;
            }

            if (forwarded && !pipe_resp.empty()) {
                try {
                    WriteNativeMessage(nlohmann::json::parse(pipe_resp));
                } catch (...) {
                    WriteNativeMessage({{"ok", true}});
                }
            } else {
                WriteNativeMessage({{"ok", false}, {"error", "NetHub is not running"}});
            }
        } catch (const std::exception& ex) {
            WriteNativeMessage({{"ok", false}, {"error", ex.what()}});
        }
    }

    return 0;
}
