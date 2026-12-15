#pragma once

#include "FtpPage.g.h"
#include "viewmodels/FtpViewModel.hpp"

#include <memory>
#include <string>
#include <vector>

namespace winrt::NetHubApp::implementation {

struct FtpPage : FtpPageT<FtpPage> {
    FtpPage();

    void ToggleServerButton_Click(winrt::Windows::Foundation::IInspectable const&,
                                  winrt::Microsoft::UI::Xaml::RoutedEventArgs const&);
    void SaveUserButton_Click(winrt::Windows::Foundation::IInspectable const&,
                              winrt::Microsoft::UI::Xaml::RoutedEventArgs const&);

    void DeleteUserButton_Click(winrt::Windows::Foundation::IInspectable const&,
                                winrt::Microsoft::UI::Xaml::RoutedEventArgs const&);

private:
    void RefreshUi();
    std::vector<std::string> user_names_;  // same order as UsersList
    std::unique_ptr<nethub::app::vm::FtpViewModel> vm_;
};

}  // namespace winrt::NetHubApp::implementation

namespace winrt::NetHubApp::factory_implementation {
struct FtpPage : FtpPageT<FtpPage, implementation::FtpPage> {};
}
