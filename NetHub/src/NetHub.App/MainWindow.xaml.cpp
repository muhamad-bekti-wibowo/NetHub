#include "pch.h"
#include "MainWindow.xaml.h"
#if __has_include("MainWindow.g.cpp")
#include "MainWindow.g.cpp"
#endif

#include "App.xaml.h"
#include "DownloadsPage.xaml.h"
#include "FtpPage.xaml.h"
#include "HotspotPage.xaml.h"
#include "SettingsPage.xaml.h"
#include "AboutPage.xaml.h"

#pragma comment(lib, "comctl32.lib")

using namespace winrt;
using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;

namespace winrt::NetHubApp::implementation {

MainWindow::MainWindow() {
    InitializeComponent();
    SetupTrayAndBackdrop();

    if (NavView().MenuItems().Size() > 0) {
        NavView().SelectedItem(NavView().MenuItems().GetAt(0));
    }
    ContentFrame().Navigate(xaml_typename<NetHubApp::DownloadsPage>());
}

MainWindow::~MainWindow() {
    tray_icon_.Destroy();
    if (hwnd_) {
        RemoveWindowSubclass(hwnd_, &MainWindow::SubclassProc, 1);
    }
}

void MainWindow::SetupTrayAndBackdrop() {
    try {
        SystemBackdrop(Microsoft::UI::Xaml::Media::MicaBackdrop());
    } catch (...) {
    }

    try {
        AppWindow().Resize({1100, 740});
    } catch (...) {
    }

    auto window_native = this->try_as<::IWindowNative>();
    if (!window_native) return;

    window_native->get_WindowHandle(&hwnd_);
    if (!hwnd_) return;

    if (HICON icon = LoadIconW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(1))) {
        SendMessageW(hwnd_, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(icon));
        SendMessageW(hwnd_, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(icon));
    }

    SetWindowSubclass(hwnd_, &MainWindow::SubclassProc, 1, reinterpret_cast<DWORD_PTR>(this));

    nethub::platform::TrayIcon::Callbacks cbs;
    cbs.on_open = [this]() {
        DispatcherQueue().TryEnqueue([this]() {
            if (hwnd_) {
                Activate();
                ShowWindow(hwnd_, SW_RESTORE);
                SetForegroundWindow(hwnd_);
            }
        });
    };
    cbs.on_pause_all = []() {
        App::Controller().Downloads().PauseAll();
    };
    cbs.on_toggle_hotspot = []() {
        App::Controller().ToggleHotspotAsync();
    };
    App::Controller().SetOnShowRequested(cbs.on_open);
    cbs.on_exit = [this]() {
        exiting_ = true;
        App::Controller().Shutdown();
        DispatcherQueue().TryEnqueue([this]() { Close(); });
    };

    tray_icon_.Create(hwnd_, L"NetHub", std::move(cbs));
}

LRESULT CALLBACK MainWindow::SubclassProc(
    HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam, UINT_PTR, DWORD_PTR ref_data) {
    auto* self = reinterpret_cast<MainWindow*>(ref_data);
    if (self) {
        if (self->tray_icon_.HandleWindowMessage(msg, wparam, lparam)) {
            return 0;
        }
        if (msg == WM_CLOSE && !self->exiting_) {
            ShowWindow(hwnd, SW_HIDE);
            return 0;
        }
    }
    return DefSubclassProc(hwnd, msg, wparam, lparam);
}

void MainWindow::NavView_SelectionChanged(
    NavigationView const&,
    NavigationViewSelectionChangedEventArgs const& args) {
    if (args.IsSettingsSelected()) {
        ContentFrame().Navigate(xaml_typename<NetHubApp::SettingsPage>());
        return;
    }

    auto item = args.SelectedItem().try_as<NavigationViewItem>();
    if (!item) return;

    const auto tag = unbox_value_or<hstring>(item.Tag(), L"");
    if (tag == L"downloads") {
        ContentFrame().Navigate(xaml_typename<NetHubApp::DownloadsPage>());
    } else if (tag == L"ftp") {
        ContentFrame().Navigate(xaml_typename<NetHubApp::FtpPage>());
    } else if (tag == L"hotspot") {
        ContentFrame().Navigate(xaml_typename<NetHubApp::HotspotPage>());
    } else if (tag == L"about") {
        ContentFrame().Navigate(xaml_typename<NetHubApp::AboutPage>());
    }
}

}  // namespace winrt::NetHubApp::implementation
