#pragma once

#include "SettingsPage.g.h"
#include "viewmodels/SettingsViewModel.hpp"

#include <memory>

namespace winrt::NetHubApp::implementation {

struct SettingsPage : SettingsPageT<SettingsPage> {
    SettingsPage();

    void SaveButton_Click(winrt::Windows::Foundation::IInspectable const&,
                          winrt::Microsoft::UI::Xaml::RoutedEventArgs const&);

private:
    std::unique_ptr<nethub::app::vm::SettingsViewModel> vm_;
};

}  // namespace winrt::NetHubApp::implementation

namespace winrt::NetHubApp::factory_implementation {
struct SettingsPage : SettingsPageT<SettingsPage, implementation::SettingsPage> {};
}
