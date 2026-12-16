#pragma once

#include "HotspotPage.g.h"
#include "viewmodels/HotspotViewModel.hpp"

#include <array>
#include <memory>

namespace winrt::NetHubApp::implementation {

struct HotspotPage : HotspotPageT<HotspotPage> {
    HotspotPage();

    void ToggleHotspotButton_Click(winrt::Windows::Foundation::IInspectable const&,
                                   winrt::Microsoft::UI::Xaml::RoutedEventArgs const&);
    void BandCombo_SelectionChanged(winrt::Windows::Foundation::IInspectable const&,
                                    winrt::Microsoft::UI::Xaml::Controls::SelectionChangedEventArgs const&);
    void RefreshButton_Click(winrt::Windows::Foundation::IInspectable const&,
                             winrt::Microsoft::UI::Xaml::RoutedEventArgs const&);

private:
    void RefreshUi();
    void LoadProfileIntoInputs(int band);
    void StoreInputsIntoProfile(int band);
    std::array<nethub::core::HotspotProfile, 4> profiles_;
    int last_band_{0};
    bool ready_{false};
    std::unique_ptr<nethub::app::vm::HotspotViewModel> vm_;
};

}  // namespace winrt::NetHubApp::implementation

namespace winrt::NetHubApp::factory_implementation {
struct HotspotPage : HotspotPageT<HotspotPage, implementation::HotspotPage> {};
}
