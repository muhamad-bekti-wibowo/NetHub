#include "pch.h"
#include "DownloadsPage.xaml.h"
#if __has_include("DownloadsPage.g.cpp")
#include "DownloadsPage.g.cpp"
#endif

#include "App.xaml.h"

#include <cmath>
#include <iomanip>
#include <sstream>

using namespace winrt;
using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;

namespace winrt::NetHubApp::implementation {

namespace {

std::string FormatBytes(uint64_t bytes) {
    constexpr double kKB = 1024.0;
    constexpr double kMB = kKB * 1024.0;
    constexpr double kGB = kMB * 1024.0;
    std::ostringstream oss;
    oss << std::fixed << std::setprecision(1);
    if (bytes >= static_cast<uint64_t>(kGB)) {
        oss << (static_cast<double>(bytes) / kGB) << " GB";
    } else if (bytes >= static_cast<uint64_t>(kMB)) {
        oss << (static_cast<double>(bytes) / kMB) << " MB";
    } else if (bytes >= static_cast<uint64_t>(kKB)) {
        oss << (static_cast<double>(bytes) / kKB) << " KB";
    } else {
        oss << bytes << " B";
    }
    return oss.str();
}

std::string FormatSpeed(double speed_bps) {
    if (speed_bps >= 1024.0 * 1024.0) {
        std::ostringstream oss;
        oss << std::fixed << std::setprecision(1) << (speed_bps / (1024.0 * 1024.0)) << " MB/s";
        return oss.str();
    }
    return std::to_string(static_cast<uint64_t>(speed_bps / 1024.0)) + " KB/s";
}

std::string FormatRowText(const nethub::app::vm::DownloadItemVm& item) {
    std::ostringstream oss;
    oss << item.filename << "  [" << item.status << "]  "
        << static_cast<int>(item.progress_percent) << "%  ("
        << FormatBytes(item.downloaded_bytes) << " / " << FormatBytes(item.total_bytes) << ")  "
        << FormatSpeed(item.speed_bps) << "  ETA: " << item.eta_text;
    return oss.str();
}

}  // namespace

DownloadsPage::DownloadsPage() {
    InitializeComponent();
    vm_ = std::make_unique<nethub::app::vm::DownloadsViewModel>(App::Controller());
    vm_->SetOnUpdated([weak = get_weak()]() {
        if (auto self = weak.get()) {
            self->ScheduleRefresh();
        }
    });
    RefreshList();
}

void DownloadsPage::ScheduleRefresh() {
    if (refresh_queued_.exchange(true)) {
        return;
    }
    DispatcherQueue().TryEnqueue([weak = get_weak()]() {
        if (auto self = weak.get()) {
            self->refresh_queued_.store(false);
            self->RefreshList();
        }
    });
}

void DownloadsPage::RefreshList() {
    items_ = vm_->Items();

    bool same_layout = (items_.size() == row_widgets_.size());
    if (same_layout) {
        for (size_t i = 0; i < items_.size(); ++i) {
            if (items_[i].id != row_widgets_[i].id) {
                same_layout = false;
                break;
            }
        }
    }

    if (same_layout) {
        for (size_t i = 0; i < items_.size(); ++i) {
            auto& row = row_widgets_[i];
            const std::string text = FormatRowText(items_[i]);
            if (text != row.last_text) {
                row.last_text = text;
                row.label.Text(to_hstring(text));
            }
            if (std::abs(items_[i].progress_percent - row.last_pct) >= 0.1) {
                row.last_pct = items_[i].progress_percent;
                row.bar.Value(items_[i].progress_percent);
            }
        }
        UpdateSegmentDetails();
        return;
    }

    const auto selected_id = SelectedDownloadId();
    DownloadsList().Items().Clear();
    row_widgets_.clear();
    row_widgets_.reserve(items_.size());

    int32_t restore_idx = -1;
    for (size_t i = 0; i < items_.size(); ++i) {
        const auto& item = items_[i];
        const std::string text = FormatRowText(item);

        StackPanel panel;
        panel.Spacing(4);
        panel.Padding(ThicknessHelper::FromLengths(0, 4, 0, 4));

        TextBlock label;
        label.Text(to_hstring(text));
        label.TextWrapping(TextWrapping::NoWrap);

        ProgressBar bar;
        bar.Minimum(0.0);
        bar.Maximum(100.0);
        bar.Value(item.progress_percent);

        panel.Children().Append(label);
        panel.Children().Append(bar);
        DownloadsList().Items().Append(panel);

        DownloadRowWidget row;
        row.id = item.id;
        row.label = label;
        row.bar = bar;
        row.last_text = text;
        row.last_pct = item.progress_percent;
        row_widgets_.push_back(std::move(row));

        if (selected_id && *selected_id == item.id) {
            restore_idx = static_cast<int32_t>(i);
        }
    }
    if (restore_idx >= 0) {
        DownloadsList().SelectedIndex(restore_idx);
    }
    UpdateSegmentDetails();
}

std::optional<int64_t> DownloadsPage::SelectedDownloadId() {
    const int32_t idx = DownloadsList().SelectedIndex();
    if (idx < 0 || static_cast<size_t>(idx) >= items_.size()) {
        return std::nullopt;
    }
    return items_[static_cast<size_t>(idx)].id;
}

void DownloadsPage::AddButton_Click(Windows::Foundation::IInspectable const&, RoutedEventArgs const&) {
    const std::string url = to_string(UrlInput().Text());
    if (url.empty()) return;
    const double raw_segs = SegmentsInput().Value();
    const uint32_t segs = std::isnan(raw_segs) ? 8U : static_cast<uint32_t>(std::max(1.0, raw_segs));
    vm_->AddDownload(url, to_string(DestInput().Text()), segs, true);
    UrlInput().Text(L"");
    RefreshList();
}

void DownloadsPage::PauseButton_Click(Windows::Foundation::IInspectable const&, RoutedEventArgs const&) {
    if (auto id = SelectedDownloadId()) vm_->Pause(*id);
}

void DownloadsPage::ResumeButton_Click(Windows::Foundation::IInspectable const&, RoutedEventArgs const&) {
    if (auto id = SelectedDownloadId()) vm_->Resume(*id);
}

void DownloadsPage::RemoveButton_Click(Windows::Foundation::IInspectable const&, RoutedEventArgs const&) {
    if (auto id = SelectedDownloadId()) {
        vm_->Remove(*id, false);
        RefreshList();
    }
}

void DownloadsPage::OpenFolderButton_Click(Windows::Foundation::IInspectable const&, RoutedEventArgs const&) {
    const auto dir = to_hstring(App::Controller().Settings().Get().download_dir);
    ShellExecuteW(nullptr, L"open", dir.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

void DownloadsPage::CategoryCombo_SelectionChanged(
    Windows::Foundation::IInspectable const&, SelectionChangedEventArgs const&) {
    if (!vm_) return;
    if (auto item = CategoryCombo().SelectedItem().try_as<ComboBoxItem>()) {
        vm_->SetCategoryFilter(to_string(unbox_value_or<hstring>(item.Content(), L"All")));
        RefreshList();
    }
}

void DownloadsPage::DownloadsList_SelectionChanged(
    Windows::Foundation::IInspectable const&, SelectionChangedEventArgs const&) {
    UpdateSegmentDetails();
}

void DownloadsPage::UpdateSegmentDetails() {
    const int32_t idx = DownloadsList().SelectedIndex();
    if (idx < 0 || static_cast<size_t>(idx) >= items_.size()) {
        SegmentDetailsText().Text(L"Pilih item download untuk melihat rincian segmen.");
        return;
    }
    const auto& item = items_[static_cast<size_t>(idx)];
    std::ostringstream oss;
    oss << "URL: " << item.url << " | Kategori: " << item.category
        << " | Segmen (" << item.segments.size() << "): ";
    for (const auto& s : item.segments) {
        oss << "[#" << s.index << ": " << FormatBytes(s.DownloadedBytes()) << "] ";
    }
    SegmentDetailsText().Text(to_hstring(oss.str()));
}

}  // namespace winrt::NetHubApp::implementation
