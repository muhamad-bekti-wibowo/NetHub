#include "pch.h"
#include "App.xaml.h"
#include "MainWindow.xaml.h"

using namespace winrt;
using namespace Microsoft::UI::Xaml;

namespace winrt::NetHubApp::implementation {

std::unique_ptr<nethub::app::AppController> App::controller_;

App::App() {
    InitializeComponent();
    UnhandledException([](IInspectable const&, UnhandledExceptionEventArgs const& e) {
        try {
            Controller().Initialize();
            Controller().Logger().Error("UI", winrt::to_string(e.Message()));
        } catch (...) {
        }
#if defined(_DEBUG)
        if (IsDebuggerPresent()) {
            __debugbreak();
        }
#endif
    });
}

nethub::app::AppController& App::Controller() {
    if (!controller_) {
        controller_ = std::make_unique<nethub::app::AppController>();
    }
    return *controller_;
}

void App::OnLaunched(LaunchActivatedEventArgs const&) {
    if (!instance_.TryAcquirePrimary()) {
        std::string response;
        (void)nethub::platform::SingleInstance::ForwardPayloadToPrimary(R"({"type":"show"})",
                                                                        response);
        ::ExitProcess(0);
    }
    Controller().Initialize();
    window_ = make<MainWindow>();
    // "--minimized" (autostart) keeps only the tray icon.
    if (std::wstring_view(GetCommandLineW()).find(L"--minimized") == std::wstring_view::npos) {
        window_.Activate();
    }
}

}  // namespace winrt::NetHubApp::implementation
