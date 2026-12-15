#include <gtest/gtest.h>

#include "nethub/core/Database.hpp"
#include "nethub/core/PathUtils.hpp"
#include "nethub/core/EventBus.hpp"
#include "nethub/core/Logger.hpp"
#include "nethub/ftp/CommandParser.hpp"
#include "nethub/ftp/DataChannel.hpp"
#include "nethub/ftp/FtpServer.hpp"
#include "nethub/ftp/MdnsAdvertiser.hpp"
#include "nethub/ftp/UserStore.hpp"
#include "nethub/ftp/VirtualFs.hpp"

#include <asio.hpp>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

namespace {

std::filesystem::path MakeTempDir(const char* name) {
    auto p = std::filesystem::temp_directory_path() / "nethub_tests" / name;
    std::error_code ec;
    std::filesystem::remove_all(p, ec);
    std::filesystem::create_directories(p, ec);
    return p;
}

class SimpleFtpClient {
public:
    SimpleFtpClient(uint16_t port)
        : socket_(io_) {
        socket_.connect(asio::ip::tcp::endpoint(asio::ip::make_address_v4("127.0.0.1"), port));
    }

    std::string ReadResponse() {
        std::string out;
        std::string first_code;
        for (;;) {
            asio::read_until(socket_, buf_, '\n');
            std::istream is(&buf_);
            std::string line;
            std::getline(is, line);
            if (!line.empty() && line.back() == '\r') line.pop_back();
            out += line + "\n";
            if (first_code.empty() && line.size() >= 4 && line[3] == '-') {
                first_code = line.substr(0, 3);
                continue;
            }
            if (!first_code.empty()) {
                if (line.rfind(first_code + " ", 0) == 0) break;
                continue;
            }
            if (line.size() >= 3 && line[3] == ' ') break;
            break;
        }
        return out;
    }

    std::string Command(std::string_view cmd) {
        const std::string line = std::string(cmd) + "\r\n";
        asio::write(socket_, asio::buffer(line));
        return ReadResponse();
    }

    asio::ip::tcp::socket OpenEpsvData(const std::string& epsv_resp) {
        auto p1 = epsv_resp.find("|||");
        auto p2 = epsv_resp.find("|)", p1 + 3);
        const uint16_t port = static_cast<uint16_t>(std::stoi(epsv_resp.substr(p1 + 3, p2 - (p1 + 3))));
        asio::ip::tcp::socket data(io_);
        data.connect(asio::ip::tcp::endpoint(asio::ip::make_address_v4("127.0.0.1"), port));
        return data;
    }

private:
    asio::io_context io_;
    asio::ip::tcp::socket socket_;
    asio::streambuf buf_;
};

TEST(FtpCommandParserTest, ParsesValidAndRejectsMalformed) {
    using nethub::ftp::CommandParser;

    auto c1 = CommandParser::Parse("user alice\r\n");
    ASSERT_TRUE(c1.has_value());
    EXPECT_EQ(c1->verb, "USER");
    EXPECT_EQ(c1->arg, "alice");

    auto c2 = CommandParser::Parse("  pwd  ");
    ASSERT_TRUE(c2.has_value());
    EXPECT_EQ(c2->verb, "PWD");
    EXPECT_TRUE(c2->arg.empty());

    EXPECT_FALSE(CommandParser::Parse("").has_value());
    EXPECT_FALSE(CommandParser::Parse("   \r\n").has_value());
    EXPECT_FALSE(CommandParser::Parse("RETR file\rname").has_value());
    EXPECT_FALSE(CommandParser::Parse(std::string(5000, 'A')).has_value());
    EXPECT_FALSE(CommandParser::Parse("1234 arg").has_value());
}

TEST(FtpVirtualFsTest, BlocksTraversalAndPrefixEscape) {
    const auto root = MakeTempDir("vfs");
    const auto ftp_root = root / "ftp";
    const auto secret_sibling = root / "ftp_secret";
    std::filesystem::create_directories(ftp_root / "sub");
    std::filesystem::create_directories(secret_sibling);

    nethub::ftp::VirtualFs vfs(ftp_root);
    EXPECT_EQ(nethub::ftp::VirtualFs::NormalizeVirtualPath("/sub", "../../../../etc/passwd"),
              "/etc/passwd");

    auto resolved_escape = vfs.Resolve("/sub", "../../../ftp_secret/file.txt");
    ASSERT_TRUE(resolved_escape.has_value());
    // Must map inside ftp_root, never into sibling ftp_secret
    EXPECT_EQ(resolved_escape->parent_path().parent_path(), vfs.RootDir());
}

TEST(FtpUserStoreTest, Pbkdf2AuthAndPermissions) {
    const auto root = MakeTempDir("ftp_users");
    nethub::core::Database db(root / "test.db");
    db.Migrate();
    nethub::ftp::UserStore store(db);

    ASSERT_TRUE(store.CreateUser("budi", "Rahasia123!", nethub::core::PathToUtf8(root / "share"), true, true, false));
    EXPECT_FALSE(store.Authenticate("budi", "wrong").has_value());

    auto u = store.Authenticate("budi", "Rahasia123!");
    ASSERT_TRUE(u.has_value());
    EXPECT_TRUE(u->can_read);
    EXPECT_TRUE(u->can_write);
    EXPECT_FALSE(u->can_delete);
}

TEST(FtpMdnsAndDataChannelTest, ValidatesNamesAndPortFormatting) {
    EXPECT_TRUE(nethub::ftp::MdnsAdvertiser::IsValidInstanceName("nethub-share-1"));
    EXPECT_FALSE(nethub::ftp::MdnsAdvertiser::IsValidInstanceName("-bad"));
    EXPECT_FALSE(nethub::ftp::MdnsAdvertiser::IsValidInstanceName("bad-"));
    EXPECT_FALSE(nethub::ftp::MdnsAdvertiser::IsValidInstanceName("bad.name"));

    EXPECT_EQ(nethub::ftp::DataChannel::FormatPasvAddress("192.168.137.1", 50000),
              "192,168,137,1,195,80");
}

TEST(FtpServerIntegrationTest, FullSessionStorRestRetrMlsdRenameDelete) {
    const auto root = MakeTempDir("ftp_e2e");
    const auto share_dir = root / "share";
    std::filesystem::create_directories(share_dir);

    nethub::core::Database db(root / "nethub.db");
    db.Migrate();
    nethub::core::EventBus bus;
    nethub::core::Logger logger(root / "logs");
    nethub::ftp::UserStore users(db);
    ASSERT_TRUE(users.CreateUser("admin", "secret123", nethub::core::PathToUtf8(share_dir), true, true, true));

    nethub::ftp::FtpServer server(users, bus, logger);
    nethub::ftp::FtpServerConfig cfg;
    cfg.port = 0;  // ephemeral
    cfg.bind_ip = "127.0.0.1";
    cfg.advertise_ip = "127.0.0.1";
    cfg.mdns_name = "";
    ASSERT_TRUE(server.Start(cfg));

    SimpleFtpClient client(server.BoundPort());
    EXPECT_EQ(client.ReadResponse().substr(0, 3), "220");
    EXPECT_EQ(client.Command("FEAT").substr(0, 4), "211-");
    EXPECT_EQ(client.Command("PWD").substr(0, 3), "530");
    EXPECT_EQ(client.Command("USER admin").substr(0, 3), "331");
    EXPECT_EQ(client.Command("PASS secret123").substr(0, 3), "230");
    EXPECT_EQ(client.Command("PWD").substr(0, 3), "257");
    EXPECT_EQ(client.Command("MKD docs").substr(0, 3), "257");
    EXPECT_EQ(client.Command("CWD docs").substr(0, 3), "250");

    // Upload via EPSV + STOR
    {
        const std::string epsv = client.Command("EPSV");
        ASSERT_EQ(epsv.substr(0, 3), "229");
        auto data = client.OpenEpsvData(epsv);
        ASSERT_EQ(client.Command("STOR hello.txt").substr(0, 3), "150");
        const std::string content = "0123456789ABCDEF";
        asio::write(data, asio::buffer(content));
        data.close();
        EXPECT_EQ(client.ReadResponse().substr(0, 3), "226");
    }

    EXPECT_EQ(client.Command("SIZE hello.txt"), "213 16\n");

    // Resume download via REST 10 + RETR
    {
        EXPECT_EQ(client.Command("REST 10").substr(0, 3), "350");
        const std::string epsv = client.Command("EPSV");
        auto data = client.OpenEpsvData(epsv);
        ASSERT_EQ(client.Command("RETR hello.txt").substr(0, 3), "150");
        std::string downloaded;
        std::array<char, 128> buf{};
        std::error_code ec;
        for (;;) {
            size_t n = data.read_some(asio::buffer(buf), ec);
            if (n > 0) downloaded.append(buf.data(), n);
            if (ec) break;
        }
        EXPECT_EQ(client.ReadResponse().substr(0, 3), "226");
        EXPECT_EQ(downloaded, "ABCDEF");
    }

    // Rename & MLSD & Delete
    EXPECT_EQ(client.Command("RNFR hello.txt").substr(0, 3), "350");
    EXPECT_EQ(client.Command("RNTO renamed.txt").substr(0, 3), "250");

    {
        const std::string epsv = client.Command("EPSV");
        auto data = client.OpenEpsvData(epsv);
        ASSERT_EQ(client.Command("MLSD").substr(0, 3), "150");
        std::string listing;
        std::array<char, 512> buf{};
        std::error_code ec;
        for (;;) {
            size_t n = data.read_some(asio::buffer(buf), ec);
            if (n > 0) listing.append(buf.data(), n);
            if (ec) break;
        }
        EXPECT_EQ(client.ReadResponse().substr(0, 3), "226");
        EXPECT_NE(listing.find("type=file;size=16;"), std::string::npos);
        EXPECT_NE(listing.find("renamed.txt"), std::string::npos);
    }

    EXPECT_EQ(client.Command("DELE renamed.txt").substr(0, 3), "250");
    EXPECT_EQ(client.Command("CDUP").substr(0, 3), "200");
    EXPECT_EQ(client.Command("RMD docs").substr(0, 3), "250");
    // Deleting the FTP root must be refused, whatever way it is spelled.
    for (const char* cmd : {"RMD /", "RMD .", "RMD docs/..", "XRMD ../.."}) {
        EXPECT_EQ(client.Command(cmd).substr(0, 3), "553") << cmd;
    }
    EXPECT_TRUE(std::filesystem::exists(share_dir));
    // FTP bounce: the data connection may only target the client itself.
    EXPECT_EQ(client.Command("PORT 10,0,0,1,195,80").substr(0, 3), "500");
    EXPECT_EQ(client.Command("QUIT").substr(0, 3), "221");

    server.Stop();
}

}  // namespace
