#include "nethub/ftp/CommandParser.hpp"
#include "nethub/ftp/VirtualFs.hpp"

#include <cstdint>
#include <cstring>
#include <string>
#include <string_view>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    std::string_view input(reinterpret_cast<const char*>(data), size);
    (void)nethub::ftp::CommandParser::Parse(input);
    (void)nethub::ftp::VirtualFs::NormalizeVirtualPath("/sub/dir", input);
    return 0;
}

#ifdef NETHUB_FUZZ_RUNNER
#include <iostream>
#include <random>
#include <vector>

int main() {
    std::mt19937_64 rng(0x4E6574487562ULL);
    const std::vector<std::string> seeds{
        "USER anonymous\r\n",
        "PASS secret\r\n",
        "RETR ../../../../Windows/System32/drivers/etc/hosts\r\n",
        "PORT 127,0,0,1,200,1\r\n",
        "EPRT |1|127.0.0.1|50000|\r\n",
        "REST 18446744073709551615\r\n",
        "LIST -la\r\n",
        std::string(5000, 'A'),
        std::string("CMD\0NULL", 8),
    };

    for (const auto& s : seeds) {
        LLVMFuzzerTestOneInput(reinterpret_cast<const uint8_t*>(s.data()), s.size());
    }

    std::vector<uint8_t> buf;
    for (int iter = 0; iter < 50000; ++iter) {
        const size_t len = rng() % 5120;
        buf.resize(len);
        for (size_t i = 0; i < len; ++i) {
            buf[i] = static_cast<uint8_t>(rng() & 0xFF);
        }
        LLVMFuzzerTestOneInput(buf.data(), buf.size());
    }
    std::cout << "Fuzz smoke passed: 50000 random/mutated inputs\n";
    return 0;
}
#endif
