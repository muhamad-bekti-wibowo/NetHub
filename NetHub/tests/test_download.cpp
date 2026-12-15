#include <gtest/gtest.h>

#include "nethub/core/Database.hpp"
#include "nethub/core/PathUtils.hpp"
#include "nethub/core/EventBus.hpp"
#include "nethub/core/Logger.hpp"
#include "nethub/core/Settings.hpp"
#include "nethub/download/Categorizer.hpp"
#include "nethub/download/DownloadManager.hpp"
#include "nethub/download/FileWriter.hpp"
#include "nethub/download/RateLimiter.hpp"
#include "nethub/download/Segment.hpp"

#include <asio.hpp>
#include <atomic>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <numeric>
#include <thread>
#include <vector>

namespace {

std::filesystem::path MakeTempDir(const char* name) {
    auto p = std::filesystem::temp_directory_path() / "nethub_tests" / name;
    std::error_code ec;
    std::filesystem::remove_all(p, ec);
    std::filesystem::create_directories(p, ec);
    return p;
}

class LocalRangeHttpServer {
public:
    explicit LocalRangeHttpServer(std::vector<uint8_t> payload, std::string etag = "\"v1\"")
        : payload_(std::move(payload)),
          etag_(std::move(etag)),
          acceptor_(io_, asio::ip::tcp::endpoint(asio::ip::make_address_v4("127.0.0.1"), 0)) {
        port_ = acceptor_.local_endpoint().port();
        running_ = true;
        thread_ = std::thread([this] { Serve(); });
    }

    ~LocalRangeHttpServer() { Stop(); }

    void Stop() {
        if (!running_.exchange(false)) return;
        std::error_code ec;
        acceptor_.close(ec);
        io_.stop();
        if (thread_.joinable()) thread_.join();
    }

    [[nodiscard]] uint16_t Port() const noexcept { return port_; }
    void FailNextSegmentRequest() { fail_once_ = true; }
    [[nodiscard]] int RangeRequestCount() const noexcept { return range_requests_.load(); }

private:
    void Serve() {
        while (running_) {
            std::error_code ec;
            asio::ip::tcp::socket sock(io_);
            acceptor_.accept(sock, ec);
            if (ec || !running_) break;

            std::thread([this, s = std::move(sock)]() mutable {
                HandleClient(std::move(s));
            }).detach();
        }
    }

    void HandleClient(asio::ip::tcp::socket sock) {
        std::error_code ec;
        asio::streambuf buf;
        asio::read_until(sock, buf, "\r\n\r\n", ec);
        if (ec) return;

        std::istream is(&buf);
        std::string req_line;
        std::getline(is, req_line);

        std::string range_hdr;
        std::string line;
        while (std::getline(is, line) && line != "\r") {
            if (line.rfind("Range:", 0) == 0 || line.rfind("range:", 0) == 0) {
                range_hdr = line.substr(6);
            }
        }

        const size_t total = payload_.size();
        size_t start = 0;
        size_t end = total > 0 ? total - 1 : 0;
        bool is_range = false;

        if (!range_hdr.empty()) {
            auto eq = range_hdr.find("bytes=");
            if (eq != std::string::npos) {
                auto dash = range_hdr.find('-', eq + 6);
                if (dash != std::string::npos) {
                    is_range = true;
                    range_requests_.fetch_add(1);
                    start = std::stoull(range_hdr.substr(eq + 6, dash - (eq + 6)));
                    std::string end_str = range_hdr.substr(dash + 1);
                    while (!end_str.empty() && (end_str.back() == '\r' || end_str.back() == ' ')) {
                        end_str.pop_back();
                    }
                    if (!end_str.empty()) {
                        end = std::min<size_t>(std::stoull(end_str), total - 1);
                    }
                }
            }
        }

        // Every request except the "bytes=0-0" probe belongs to a segment.
        if (is_range && !(start == 0 && end == 0) && fail_once_.exchange(false)) {
            const std::string error =
                "HTTP/1.1 503 Service Unavailable\r\nContent-Length: 9\r\n"
                "Connection: close\r\n\r\nERRORPAGE";
            asio::write(sock, asio::buffer(error), ec);
            return;
        }

        const size_t len = (start <= end && start < total) ? (end - start + 1) : 0;
        std::ostringstream hdr;
        if (is_range) {
            hdr << "HTTP/1.1 206 Partial Content\r\n"
                << "Content-Range: bytes " << start << "-" << end << "/" << total << "\r\n";
        } else {
            hdr << "HTTP/1.1 200 OK\r\n";
        }
        hdr << "Accept-Ranges: bytes\r\n"
            << "ETag: " << etag_ << "\r\n"
            << "Content-Length: " << len << "\r\n"
            << "Connection: close\r\n\r\n";

        const std::string hdr_str = hdr.str();
        asio::write(sock, asio::buffer(hdr_str), ec);
        if (!ec && len > 0) {
            asio::write(sock, asio::buffer(payload_.data() + start, len), ec);
        }
        sock.close(ec);
    }

    std::vector<uint8_t> payload_;
    std::string etag_;
    asio::io_context io_;
    asio::ip::tcp::acceptor acceptor_;
    uint16_t port_{0};
    std::atomic<bool> running_{false};
    std::atomic<int> range_requests_{0};
    std::atomic<bool> fail_once_{false};
    std::thread thread_;
};

TEST(DownloadCategorizerTest, MapsExtensionsCorrectly) {
    using nethub::download::Categorizer;
    using nethub::download::FileCategory;

    EXPECT_EQ(Categorizer::Classify("movie.MKV"), FileCategory::Video);
    EXPECT_EQ(Categorizer::Classify("song.flac"), FileCategory::Music);
    EXPECT_EQ(Categorizer::Classify("setup.exe"), FileCategory::Programs);
    EXPECT_EQ(Categorizer::Classify("report.pdf"), FileCategory::Documents);
    EXPECT_EQ(Categorizer::Classify("archive.7z"), FileCategory::Compressed);
    EXPECT_EQ(Categorizer::Classify("readme"), FileCategory::Other);
}

TEST(DownloadSegmentSchedulerTest, InitialAndDynamicSplit) {
    using nethub::download::SegmentScheduler;
    using nethub::download::SegmentState;

    auto segs = SegmentScheduler::CreateInitialSegments(4ULL * 1024ULL * 1024ULL, 4, true);
    ASSERT_EQ(segs.size(), 4U);
    EXPECT_EQ(segs[0].start_offset, 0ULL);
    EXPECT_EQ(segs[3].end_offset, 4ULL * 1024ULL * 1024ULL - 1);

    segs[0].state = SegmentState::Completed;
    segs[1].state = SegmentState::Running;
    segs[2].state = SegmentState::Running;
    segs[3].state = SegmentState::Completed;

    const auto spawned = SegmentScheduler::TrySplitLargestSegment(segs);
    ASSERT_TRUE(spawned.has_value());
    EXPECT_EQ(segs.size(), 5U);
    EXPECT_EQ(segs[1].end_offset + 1, spawned->start_offset);
}

TEST(DownloadFileWriterTest, PositionalOverlappedWriteAndFinalize) {
    const auto root = MakeTempDir("filewriter");
    const auto part = root / "sample.bin.part";
    const auto final_path = root / "sample.bin";

    nethub::download::FileWriter writer;
    ASSERT_TRUE(writer.Open(part, 10, true));

    const std::string second = "WORLD";
    const std::string first = "HELLO";
    ASSERT_TRUE(writer.WriteAt(5, std::as_bytes(std::span(second.data(), second.size()))));
    ASSERT_TRUE(writer.WriteAt(0, std::as_bytes(std::span(first.data(), first.size()))));
    ASSERT_TRUE(writer.FinalizeTo(final_path));

    std::ifstream ifs(final_path, std::ios::binary);
    std::string content((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
    EXPECT_EQ(content, "HELLOWORLD");
}

TEST(DownloadRateLimiterTest, ThrottlesTokens) {
    nethub::download::TokenBucketRateLimiter limiter(1024);
    EXPECT_EQ(limiter.TryConsume(512), 512ULL);
    EXPECT_EQ(limiter.TryConsume(512), 512ULL);
    EXPECT_EQ(limiter.TryConsume(512), 0ULL);
}

TEST(DownloadManagerIntegrationTest, MultiSegmentDownloadFromLocalHttpServer) {
    const auto root = MakeTempDir("dl_e2e");

    // 2 MB deterministic payload
    std::vector<uint8_t> payload(2ULL * 1024ULL * 1024ULL);
    for (size_t i = 0; i < payload.size(); ++i) {
        payload[i] = static_cast<uint8_t>((i * 131 + 17) & 0xFF);
    }

    LocalRangeHttpServer server(payload);

    nethub::core::Database db(root / "nethub.db");
    db.Migrate();
    nethub::core::SettingsStore settings(root / "settings.json");
    settings.Load();
    settings.Update([&](nethub::core::AppSettings& s) {
        s.download_dir = nethub::core::PathToUtf8(root / "downloads");
        s.default_segments = 4;
        s.categorize_downloads = false;
    });
    nethub::core::EventBus bus;
    nethub::core::Logger logger(root / "logs");

    nethub::download::DownloadManager mgr(db, settings, bus, logger);
    mgr.Start();

    nethub::download::AddDownloadRequest req;
    req.url = "http://127.0.0.1:" + std::to_string(server.Port()) + "/payload.bin";
    req.filename = "payload.bin";
    req.segments = 4;
    const int64_t id = mgr.AddDownload(req);
    ASSERT_GT(id, 0);

    bool completed = false;
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(15);
    while (std::chrono::steady_clock::now() < deadline) {
        if (auto view = mgr.GetDownload(id)) {
            if (view->record.status == nethub::download::DownloadStatus::Completed) {
                completed = true;
                break;
            }
            if (view->record.status == nethub::download::DownloadStatus::Failed) {
                FAIL() << "Download failed: " << view->record.error_message;
            }
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    mgr.Stop();
    server.Stop();

    ASSERT_TRUE(completed);
    EXPECT_GE(server.RangeRequestCount(), 4);

    const auto out_file = root / "downloads" / "payload.bin";
    ASSERT_TRUE(std::filesystem::exists(out_file));
    EXPECT_EQ(std::filesystem::file_size(out_file), payload.size());

    std::ifstream ifs(out_file, std::ios::binary);
    std::vector<uint8_t> actual(payload.size());
    ifs.read(reinterpret_cast<char*>(actual.data()), static_cast<std::streamsize>(actual.size()));
    EXPECT_EQ(actual, payload);
}

TEST(DownloadManagerIntegrationTest, QueuePauseResumeAndCancel) {
    const auto root = MakeTempDir("dl_pause_resume");

    std::vector<uint8_t> payload(512ULL * 1024ULL, 0xAB);
    LocalRangeHttpServer server(payload, "\"etag-1\"");

    nethub::core::Database db(root / "nethub.db");
    db.Migrate();
    nethub::core::SettingsStore settings(root / "settings.json");
    settings.Load();
    settings.Update([&](nethub::core::AppSettings& s) {
        s.download_dir = nethub::core::PathToUtf8(root / "downloads");
        s.default_segments = 2;
        s.categorize_downloads = false;
    });
    nethub::core::EventBus bus;
    nethub::core::Logger logger(root / "logs");

    nethub::download::DownloadManager mgr(db, settings, bus, logger);
    mgr.Start();

    nethub::download::AddDownloadRequest req;
    req.url = "http://127.0.0.1:" + std::to_string(server.Port()) + "/paused.bin";
    req.filename = "paused.bin";
    req.start_immediately = false;
    const int64_t id = mgr.AddDownload(req);
    ASSERT_GT(id, 0);

    auto v1 = mgr.GetDownload(id);
    ASSERT_TRUE(v1.has_value());
    EXPECT_EQ(v1->record.status, nethub::download::DownloadStatus::Paused);

    ASSERT_TRUE(mgr.Resume(id));
    bool completed = false;
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
    while (std::chrono::steady_clock::now() < deadline) {
        if (auto v = mgr.GetDownload(id)) {
            if (v->record.status == nethub::download::DownloadStatus::Completed) {
                completed = true;
                break;
            }
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(30));
    }
    mgr.Stop();
    server.Stop();

    ASSERT_TRUE(completed);
    EXPECT_EQ(std::filesystem::file_size(root / "downloads" / "paused.bin"), payload.size());
}

struct ManagerFixture {
    std::filesystem::path root;
    nethub::core::Database db;
    nethub::core::SettingsStore settings;
    nethub::core::EventBus bus;
    nethub::core::Logger logger;

    explicit ManagerFixture(const char* name)
        : root(MakeTempDir(name)),
          db(root / "nethub.db"),
          settings(root / "settings.json"),
          logger(root / "logs") {
        db.Migrate();
        settings.Load();
        settings.Update([&](nethub::core::AppSettings& s) {
            s.download_dir = nethub::core::PathToUtf8(root / "downloads");
            s.categorize_downloads = false;
        });
        std::filesystem::create_directories(root / "downloads");
    }
};

TEST(DownloadManagerIntegrationTest, RetriesHttpErrorAndKeepsExistingFile) {
    ManagerFixture f("dl_retry");
    const std::vector<uint8_t> payload(1024ULL * 1024ULL, 0x5A);
    LocalRangeHttpServer server(payload);
    server.FailNextSegmentRequest();
    std::ofstream(f.root / "downloads" / "data.bin") << "milik user";

    nethub::download::DownloadManager mgr(f.db, f.settings, f.bus, f.logger);
    mgr.Start();
    nethub::download::AddDownloadRequest req;
    req.url = "http://127.0.0.1:" + std::to_string(server.Port()) + "/data.bin";
    req.segments = 4;
    const int64_t id = mgr.AddDownload(req);

    bool completed = false;
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(15);
    while (!completed && std::chrono::steady_clock::now() < deadline) {
        const auto view = mgr.GetDownload(id);
        completed = view && view->record.status == nethub::download::DownloadStatus::Completed;
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    mgr.Stop();
    ASSERT_TRUE(completed);

    EXPECT_EQ(std::filesystem::file_size(f.root / "downloads" / "data.bin"), 10U);
    std::ifstream ifs(f.root / "downloads" / "data (1).bin", std::ios::binary);
    const std::vector<uint8_t> actual((std::istreambuf_iterator<char>(ifs)),
                                      std::istreambuf_iterator<char>());
    EXPECT_EQ(actual, payload);
}

TEST(DownloadManagerIntegrationTest, StopKeepsDownloadQueuedAndRemoveWhileActiveIsSafe) {
    ManagerFixture f("dl_remove");
    LocalRangeHttpServer server(std::vector<uint8_t>(4ULL * 1024ULL * 1024ULL, 1));
    nethub::download::AddDownloadRequest req;
    req.url = "http://127.0.0.1:" + std::to_string(server.Port()) + "/big.bin";
    req.speed_limit_bps = 1024;  // stays active

    int64_t id = 0;
    {
        nethub::download::DownloadManager mgr(f.db, f.settings, f.bus, f.logger);
        mgr.Start();
        id = mgr.AddDownload(req);
        std::this_thread::sleep_for(std::chrono::milliseconds(500));
        mgr.Stop();
        const auto view = mgr.GetDownload(id);
        ASSERT_TRUE(view.has_value());
        EXPECT_EQ(view->record.status, nethub::download::DownloadStatus::Queued);
    }

    nethub::download::DownloadManager mgr(f.db, f.settings, f.bus, f.logger);
    mgr.Start();
    std::this_thread::sleep_for(std::chrono::milliseconds(2500));  // past one database flush
    EXPECT_TRUE(mgr.Remove(id, true));
    std::this_thread::sleep_for(std::chrono::milliseconds(500));
    EXPECT_TRUE(mgr.ListDownloads().empty());
    EXPECT_FALSE(std::filesystem::exists(f.root / "downloads" / "big.bin.part"));
    mgr.Stop();
}

}  // namespace
