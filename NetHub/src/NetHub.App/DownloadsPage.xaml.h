#pragma once

#include "DownloadsPage.g.h"
#include "viewmodels/DownloadsViewModel.hpp"

#include <atomic>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace winrt::NetHubApp::implementation {

struct DownloadRowWidget {
    int64_t id{0};
    winrt::Microsoft::UI::Xaml::Controls::TextBlock label{nullptr};
    winrt::Microsoft::UI::Xaml::Controls::ProgressBar bar{nullptr};
    std::string last_text;
    double last_pct{-1.0};
};

struct DownloadsPage : DownloadsPageT<DownloadsPage> {
    DownloadsPage();

    void AddButton_Click(winrt::Windows::Foundation::IInspectable const&,
                         winrt::Microsoft::UI::Xaml::RoutedEventArgs const&);
    void PauseButton_Click(winrt::Windows::Foundation::IInspectable const&,
                           winrt::Microsoft::UI::Xaml::RoutedEventArgs const&);
    void ResumeButton_Click(winrt::Windows::Foundation::IInspectable const&,
                            winrt::Microsoft::UI::Xaml::RoutedEventArgs const&);
    void RemoveButton_Click(winrt::Windows::Foundation::IInspectable const&,
                            winrt::Microsoft::UI::Xaml::RoutedEventArgs const&);
    void OpenFolderButton_Click(winrt::Windows::Foundation::IInspectable const&,
                                winrt::Microsoft::UI::Xaml::RoutedEventArgs const&);
    void CategoryCombo_SelectionChanged(
        winrt::Windows::Foundation::IInspectable const&,
        winrt::Microsoft::UI::Xaml::Controls::SelectionChangedEventArgs const&);
    void DownloadsList_SelectionChanged(
        winrt::Windows::Foundation::IInspectable const&,
        winrt::Microsoft::UI::Xaml::Controls::SelectionChangedEventArgs const&);

private:
    void ScheduleRefresh();
    void RefreshList();
    void UpdateSegmentDetails();
    std::optional<int64_t> SelectedDownloadId();

    std::unique_ptr<nethub::app::vm::DownloadsViewModel> vm_;
    std::vector<nethub::app::vm::DownloadItemVm> items_;
    std::vector<DownloadRowWidget> row_widgets_;
    std::atomic<bool> refresh_queued_{false};
};

}  // namespace winrt::NetHubApp::implementation

namespace winrt::NetHubApp::factory_implementation {
struct DownloadsPage : DownloadsPageT<DownloadsPage, implementation::DownloadsPage> {};
}
