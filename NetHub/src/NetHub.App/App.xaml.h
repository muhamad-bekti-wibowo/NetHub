#pragma once

#include "App.xaml.g.h"
#include "AppController.hpp"
#include "nethub/platform/SingleInstance.hpp"

namespace winrt::NetHubApp::implementation {

struct App : AppT<App> {
    App();
    void OnLaunched(Microsoft::UI::Xaml::LaunchActivatedEventArgs const& args);

    static nethub::app::AppController& Controller();

private:
    winrt::Microsoft::UI::Xaml::Window window_{nullptr};
    nethub::platform::SingleInstance instance_{L"NetHub_SingleInstance_Mutex"};
    static std::unique_ptr<nethub::app::AppController> controller_;
};

}  // namespace winrt::NetHubApp::implementation
