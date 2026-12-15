#include "pch.h"
#include "SettingsPage.xaml.h"
#if __has_include("SettingsPage.g.cpp")
#include "SettingsPage.g.cpp"
#endif

#include "App.xaml.h"
#include "nethub/platform/SystemIntegration.hpp"

#include <filesystem>
#include <thread>

using namespace winrt;
using namespace Microsoft::UI::Xaml;

namespace winrt::NetHubApp::implementation {

SettingsPage::SettingsPage() {
    InitializeComponent();
    vm_ = std::make_unique<nethub::app::vm::SettingsViewModel>(App::Controller());

    const auto cfg = vm_->Current();
    DownloadDirInput().Text(to_hstring(cfg.download_dir));
    DefaultSegmentsInput().Value(static_cast<double>(cfg.default_segments));
    MaxConcurrentInput().Value(static_cast<double>(cfg.max_concurrent_downloads));
    SpeedLimitInput().Value(static_cast<double>(cfg.global_speed_limit_bps / 1024ULL));
    FtpPortInput().Value(static_cast<double>(cfg.ftp_port));
    MdnsNameInput().Text(to_hstring(cfg.ftp_mdns_name));
    CategorizeCheck().IsChecked(cfg.categorize_downloads);
    AutostartCheck().IsChecked(cfg.autostart);
    BrowserCheck().IsChecked(cfg.browser_integration);
}

void SettingsPage::SaveButton_Click(Windows::Foundation::IInspectable const&, RoutedEventArgs const&) {
    auto cfg = vm_->Current();
    cfg.download_dir = to_string(DownloadDirInput().Text());
    cfg.default_segments = static_cast<uint32_t>(std::max(1.0, DefaultSegmentsInput().Value()));
    cfg.max_concurrent_downloads = static_cast<uint32_t>(std::max(1.0, MaxConcurrentInput().Value()));
    cfg.global_speed_limit_bps = static_cast<uint64_t>(std::max(0.0, SpeedLimitInput().Value())) * 1024ULL;
    cfg.ftp_port = static_cast<uint16_t>(std::clamp(FtpPortInput().Value(), 1.0, 65535.0));
    cfg.ftp_mdns_name = to_string(MdnsNameInput().Text());
    cfg.categorize_downloads = unbox_value_or<bool>(CategorizeCheck().IsChecked(), true);
    cfg.autostart = unbox_value_or<bool>(AutostartCheck().IsChecked(), false);
    cfg.browser_integration = unbox_value_or<bool>(BrowserCheck().IsChecked(), true);
    const bool port_changed = cfg.ftp_port != vm_->Current().ftp_port;
    vm_->Save(cfg);

    wchar_t exe_buf[MAX_PATH]{};
    GetModuleFileNameW(nullptr, exe_buf, MAX_PATH);
    (void)vm_->ApplyAutostart(cfg.autostart, exe_buf);

    SavedNotice().Text(L"Pengaturan tersimpan.");

    if (port_changed) {
        const auto helper = std::filesystem::path(exe_buf).parent_path() / L"NetHub.Elevated.exe";
        std::thread([helper, cfg] {
            nethub::platform::FirewallClient::AddFtpRules(
                helper, cfg.ftp_port, cfg.ftp_passive_port_start, cfg.ftp_passive_port_end);
        }).detach();
        SavedNotice().Text(L"Tersimpan. Setujui prompt admin untuk firewall, lalu mulai ulang FTP.");
    }
}

}  // namespace winrt::NetHubApp::implementation
