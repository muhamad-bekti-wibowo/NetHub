#include "../FtpSessionImpl.hpp"

#include <cctype>

namespace nethub::ftp {

bool FtpSession::HandleInfoCommand(const ParsedCommand& cmd) {
    if (cmd.verb == "NOOP") {
        SendLine("200 OK.");
        return true;
    }

    if (cmd.verb == "SYST") {
        SendLine("215 UNIX Type: L8");
        return true;
    }

    if (cmd.verb == "FEAT") {
        SendLine(
            "211-Features:\r\n"
            " PASV\r\n"
            " EPSV\r\n"
            " EPRT\r\n"
            " REST STREAM\r\n"
            " SIZE\r\n"
            " MDTM\r\n"
            " MLSD\r\n"
            " MLST type*;size*;modify*;\r\n"
            " UTF8\r\n"
            "211 End");
        return true;
    }

    if (cmd.verb == "OPTS") {
        std::string upper = cmd.arg;
        for (char& c : upper) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        if (upper.rfind("UTF8", 0) == 0) {
            utf8_enabled_ = (upper.find("OFF") == std::string::npos);
            SendLine("200 UTF8 mode updated.");
        } else {
            SendLine("200 OK");
        }
        return true;
    }

    if (cmd.verb == "STAT") {
        SendLine("211 Status OK.");
        return true;
    }

    if (cmd.verb == "TYPE") {
        if (cmd.arg.empty()) {
            SendLine("501 Syntax error in parameters.");
            return true;
        }
        const char t = static_cast<char>(std::toupper(static_cast<unsigned char>(cmd.arg.front())));
        if (t == 'I' || t == 'A') {
            transfer_type_ = t;
            SendLine("200 Type set.");
        } else {
            SendLine("504 Command not implemented for that parameter.");
        }
        return true;
    }

    return false;
}

}  // namespace nethub::ftp
