#pragma once

#include "App.xaml.g.h"
#include "AppController.hpp"

namespace winrt::NetHubApp::implementation {

struct App : AppT<App> {
    App();
    void OnLaunched(Microsoft::UI::Xaml::LaunchActivatedEventArgs const& args);

    static nethub::app::AppController& Controller();

private:
    winrt::Microsoft::UI::Xaml::Window window_{nullptr};
    static std::unique_ptr<nethub::app::AppController> controller_;
};

}  // namespace winrt::NetHubApp::implementation
