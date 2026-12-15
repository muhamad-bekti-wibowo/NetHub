#pragma once

#include "HotspotPage.g.h"
#include "viewmodels/HotspotViewModel.hpp"

#include <memory>

namespace winrt::NetHubApp::implementation {

struct HotspotPage : HotspotPageT<HotspotPage> {
    HotspotPage();

    void ToggleHotspotButton_Click(winrt::Windows::Foundation::IInspectable const&,
                                   winrt::Microsoft::UI::Xaml::RoutedEventArgs const&);
    void RefreshButton_Click(winrt::Windows::Foundation::IInspectable const&,
                             winrt::Microsoft::UI::Xaml::RoutedEventArgs const&);

private:
    void RefreshUi();
    std::unique_ptr<nethub::app::vm::HotspotViewModel> vm_;
};

}  // namespace winrt::NetHubApp::implementation

namespace winrt::NetHubApp::factory_implementation {
struct HotspotPage : HotspotPageT<HotspotPage, implementation::HotspotPage> {};
}
