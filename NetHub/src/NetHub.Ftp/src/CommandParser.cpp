#include "nethub/ftp/CommandParser.hpp"

#include <cctype>

namespace nethub::ftp {

namespace {

bool IsWhitespace(char ch) noexcept {
    return ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n';
}

bool HasIllegalControlChars(std::string_view sv) noexcept {
    for (unsigned char c : sv) {
        if (c == '\0' || c == '\r' || c == '\n') {
            return true;
        }
    }
    return false;
}

}  // namespace

std::optional<ParsedCommand> CommandParser::Parse(std::string_view line) {
    if (line.size() > kMaxLineLength) {
        return std::nullopt;
    }

    while (!line.empty() && (line.back() == '\n' || line.back() == '\r')) {
        line.remove_suffix(1);
    }

    if (HasIllegalControlChars(line)) {
        return std::nullopt;
    }

    while (!line.empty() && IsWhitespace(line.front())) {
        line.remove_prefix(1);
    }
    while (!line.empty() && IsWhitespace(line.back())) {
        line.remove_suffix(1);
    }

    if (line.empty()) {
        return std::nullopt;
    }

    const size_t sep = line.find_first_of(" \t");
    std::string_view verb_view = (sep == std::string_view::npos) ? line : line.substr(0, sep);
    std::string_view arg_view = (sep == std::string_view::npos) ? std::string_view{} : line.substr(sep + 1);

    for (unsigned char c : verb_view) {
        if (!std::isalpha(c)) {
            return std::nullopt;
        }
    }

    while (!arg_view.empty() && (arg_view.front() == ' ' || arg_view.front() == '\t')) {
        arg_view.remove_prefix(1);
    }

    ParsedCommand out;
    out.verb.reserve(verb_view.size());
    for (unsigned char c : verb_view) {
        out.verb.push_back(static_cast<char>(std::toupper(c)));
    }
    out.arg.assign(arg_view);
    return out;
}

}  // namespace nethub::ftp
