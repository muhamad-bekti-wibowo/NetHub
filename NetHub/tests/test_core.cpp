#include <gtest/gtest.h>

#include "nethub/core/Database.hpp"
#include "nethub/core/EventBus.hpp"
#include "nethub/core/Logger.hpp"
#include "nethub/core/Paths.hpp"
#include "nethub/core/Settings.hpp"

#include <atomic>
#include <filesystem>
#include <fstream>
#include <variant>

namespace {

std::filesystem::path MakeTempDir(const char* name) {
    auto p = std::filesystem::temp_directory_path() / "nethub_tests" / name;
    std::error_code ec;
    std::filesystem::remove_all(p, ec);
    std::filesystem::create_directories(p, ec);
    return p;
}

TEST(CorePathsTest, SubpathsResolveUnderRoot) {
    const auto root = MakeTempDir("paths");
    nethub::core::Paths paths(root);
    paths.EnsureDirectoriesExist();

    EXPECT_EQ(paths.DataDir(), root);
    EXPECT_TRUE(std::filesystem::exists(paths.LogsDir()));
    EXPECT_EQ(paths.SettingsPath(), root / "settings.json");
    EXPECT_EQ(paths.DatabasePath(), root / "nethub.db");
}

TEST(CoreSettingsTest, SaveLoadAndNotify) {
    const auto root = MakeTempDir("settings");
    nethub::core::SettingsStore store(root / "settings.json");
    EXPECT_TRUE(store.Load());

    std::atomic<uint16_t> notified_port{0};
    const auto id = store.OnChanged([&](const nethub::core::AppSettings& s) {
        notified_port = s.ftp_port;
    });

    store.Update([](nethub::core::AppSettings& s) {
        s.ftp_port = 2222;
        s.default_segments = 12;
    });
    EXPECT_EQ(notified_port.load(), 2222);

    nethub::core::SettingsStore reloaded(root / "settings.json");
    EXPECT_TRUE(reloaded.Load());
    EXPECT_EQ(reloaded.Get().ftp_port, 2222);
    EXPECT_EQ(reloaded.Get().default_segments, 12U);

    store.RemoveListener(id);
}

TEST(CoreSettingsTest, HotspotProfilesPerBandAndMigration) {
    const auto root = MakeTempDir("settings_band");
    {
        std::ofstream old(root / "settings.json");  // format lama: satu SSID untuk semua band
        old << R"({"hotspot_ssid":"Lama","hotspot_password":"passlama123","hotspot_band":2})";
    }
    nethub::core::SettingsStore migrated(root / "settings.json");
    ASSERT_TRUE(migrated.Load());
    EXPECT_EQ(migrated.Get().hotspot_profiles[2].ssid, "Lama");
    EXPECT_EQ(migrated.Get().hotspot_profiles[0].ssid, "Lama");
    EXPECT_EQ(migrated.Get().hotspot_profiles[1].ssid, "NetHub-2.4G");

    migrated.Update([](nethub::core::AppSettings& s) {
        s.hotspot_profiles[1] = {"Rumah24", "password24"};
        s.hotspot_profiles[2] = {"Rumah5", "password5g"};
        s.hotspot_band = 1;
    });
    nethub::core::SettingsStore reloaded(root / "settings.json");
    ASSERT_TRUE(reloaded.Load());
    EXPECT_EQ(reloaded.Get().hotspot_profiles[1].ssid, "Rumah24");
    EXPECT_EQ(reloaded.Get().hotspot_profiles[2].password, "password5g");
    EXPECT_EQ(reloaded.Get().hotspot_ssid, "Rumah24");   // aktif = profil band terpilih
    EXPECT_EQ(reloaded.Get().hotspot_password, "password24");
}

TEST(CoreDatabaseTest, MigrateAndTransactionRollback) {
    const auto root = MakeTempDir("db");
    nethub::core::Database db(root / "test.db");
    db.Migrate();

    {
        nethub::core::Database::Transaction tx(db);
        auto st = db.Prepare(
            "INSERT INTO ftp_users(username, password_hash, salt, root_path, created_at) "
            "VALUES ('u1', 'h', 's', 'C:/tmp', 1);");
        st.Execute();
        // Rollback on scope exit without Commit()
    }

    auto q = db.Prepare("SELECT COUNT(*) FROM ftp_users;");
    ASSERT_TRUE(q.Step());
    EXPECT_EQ(q.ColumnInt(0), 0);
}

TEST(CoreEventBusAndLoggerTest, PublishAndWriteLog) {
    const auto root = MakeTempDir("logger");
    nethub::core::Logger logger(root / "logs", 30);
    logger.Info("Test", "Hello NetHub");

    bool found_log = false;
    for (const auto& entry : std::filesystem::directory_iterator(root / "logs")) {
        if (entry.path().extension() == ".log") {
            std::ifstream ifs(entry.path());
            std::string content((std::istreambuf_iterator<char>(ifs)),
                                std::istreambuf_iterator<char>());
            if (content.find("Hello NetHub") != std::string::npos) {
                found_log = true;
            }
        }
    }
    EXPECT_TRUE(found_log);

    nethub::core::EventBus bus;
    int seen_id = 0;
    auto sub = bus.Subscribe([&](const nethub::core::NetHubEvent& ev) {
        if (const auto* prog = std::get_if<nethub::core::DownloadProgressEvent>(&ev)) {
            seen_id = static_cast<int>(prog->download_id);
        }
    });
    bus.Publish(nethub::core::DownloadProgressEvent{42, 100, 200, 10.0, 4});
    EXPECT_EQ(seen_id, 42);
    bus.Unsubscribe(sub);
}

}  // namespace
