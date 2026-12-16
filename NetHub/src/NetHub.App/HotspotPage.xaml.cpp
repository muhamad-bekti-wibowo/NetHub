#include "pch.h"
#include "HotspotPage.xaml.h"
#if __has_include("HotspotPage.g.cpp")
#include "HotspotPage.g.cpp"
#endif

#include "App.xaml.h"
#include "QrView.hpp"
#include "nethub/hotspot/QrBuilder.hpp"

using namespace winrt;
using namespace Microsoft::UI::Xaml;

namespace winrt::NetHubApp::implementation {

HotspotPage::HotspotPage() {
    InitializeComponent();
    vm_ = std::make_unique<nethub::app::vm::HotspotViewModel>(App::Controller());
    vm_->SetOnUpdated([weak = get_weak()]() {
        if (auto self = weak.get()) {
            self->DispatcherQueue().TryEnqueue([weak]() {
                if (auto s = weak.get()) s->RefreshUi();
            });
        }
    });

    const auto cfg = App::Controller().Settings().Get();
    ModeCombo().SelectedIndex(static_cast<int32_t>(cfg.hotspot_mode));
    profiles_ = cfg.hotspot_profiles;
    BandCombo().SelectedIndex(cfg.hotspot_band);

    const auto caps = vm_->Capabilities();
    std::string info = caps.diagnostic_message;
    if (caps.mobile_hotspot_supported) {
        const uint32_t mask = nethub::hotspot::MobileHotspot::SupportedBandMask();
        const char* names[] = {"Otomatis", "2.4 GHz", "5 GHz", "6 GHz"};
        std::string bands;
        for (uint32_t i = 1; i <= 3; ++i) {
            const bool ok = (mask & (1u << i)) != 0;
            if (auto item = BandCombo().Items().GetAt(i).try_as<Microsoft::UI::Xaml::Controls::ComboBoxItem>()) {
                item.IsEnabled(ok);
            }
            if (ok) bands += std::string(bands.empty() ? "" : ", ") + names[i];
        }
        info += std::string("\nBand hotspot didukung: ") + (bands.empty() ? "Otomatis saja" : bands);
        if (!(mask & (1u << 3))) {
            info += "\nCatatan: Wi-Fi 6 (802.11ax) bekerja di 2.4 dan 5 GHz. Band 6 GHz hanya ada di adapter Wi-Fi 6E/7.";
        }
        if (!(mask & (1u << cfg.hotspot_band)) && cfg.hotspot_band != 0) BandCombo().SelectedIndex(0);
    }
    CapabilityInfoBar().Message(to_hstring(info));
    last_band_ = std::max<int32_t>(0, BandCombo().SelectedIndex());
    LoadProfileIntoInputs(last_band_);
    ready_ = true;
    RefreshUi();
}

void HotspotPage::RefreshUi() {
    const auto st = vm_->Status();
    const bool busy = vm_->IsBusy();
    ToggleHotspotButton().IsEnabled(!busy);
    ToggleHotspotButton().Content(box_value(
        busy ? L"Memproses..." : st.active ? L"Matikan Hotspot" : L"Nyalakan Hotspot"));
    if (st.active) {
        HotspotStatusText().Text(to_hstring(
            "Aktif | SSID: " + st.ssid + " | IP: " + st.ip_address));
        const std::string payload = nethub::hotspot::QrBuilder::FormatWifiPayload(
            App::Controller().Settings().Get().hotspot_ssid,
            App::Controller().Settings().Get().hotspot_password);
        WifiPayloadText().Text(L"Pindai QR ini untuk tersambung:");
        nethub::app::DrawQr(WifiQrCanvas(), payload);
    } else {
        HotspotStatusText().Text(to_hstring(
            st.error_message.empty() ? "Status: Mati" : ("Error: " + st.error_message)));
        WifiPayloadText().Text(L"");
        nethub::app::DrawQr(WifiQrCanvas(), "");
    }

    ClientsList().Items().Clear();
    for (const auto& c : st.clients) {
        const std::string line =
            c.ip_address + "  |  " + c.mac_address +
            (c.hostname.empty() ? "" : ("  (" + c.hostname + ")"));
        ClientsList().Items().Append(box_value(to_hstring(line)));
    }
}

void HotspotPage::LoadProfileIntoInputs(int band) {
    const auto& p = profiles_[static_cast<size_t>(band)];
    SsidInput().Text(to_hstring(p.ssid));
    PasswordInput().Password(to_hstring(p.password));
}

void HotspotPage::StoreInputsIntoProfile(int band) {
    profiles_[static_cast<size_t>(band)] = {to_string(SsidInput().Text()),
                                            to_string(PasswordInput().Password())};
}

void HotspotPage::BandCombo_SelectionChanged(Windows::Foundation::IInspectable const&,
                                             Controls::SelectionChangedEventArgs const&) {
    const int band = BandCombo().SelectedIndex();
    if (!ready_ || band < 0 || band > 3 || band == last_band_) return;
    StoreInputsIntoProfile(last_band_);   // simpan ketikan band sebelumnya
    last_band_ = band;
    LoadProfileIntoInputs(band);
}

void HotspotPage::ToggleHotspotButton_Click(Windows::Foundation::IInspectable const&, RoutedEventArgs const&) {
    const auto mode = static_cast<nethub::core::HotspotPreference>(
        std::max<int32_t>(0, ModeCombo().SelectedIndex()));
    const int band = std::max<int32_t>(0, BandCombo().SelectedIndex());
    StoreInputsIntoProfile(band);
    last_band_ = band;
    vm_->UpdateConfig(mode, profiles_, band);
    vm_->ToggleHotspot();
    RefreshUi();
}

void HotspotPage::RefreshButton_Click(Windows::Foundation::IInspectable const&, RoutedEventArgs const&) {
    RefreshUi();
}

}  // namespace winrt::NetHubApp::implementation
