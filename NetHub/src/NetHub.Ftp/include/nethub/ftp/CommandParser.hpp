#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace nethub::ftp {

struct ParsedCommand {
    std::string verb;
    std::string arg;
};

class CommandParser {
public:
    static constexpr size_t kMaxLineLength = 4096;

    // Parses a single FTP control line (`\r\n` optional).
    // Returns std::nullopt if empty, oversized, or containing illegal control characters.
    [[nodiscard]] static std::optional<ParsedCommand> Parse(std::string_view line);
};

}  // namespace nethub::ftp
