#include "HotspotViewModel.hpp"

#include "nethub/hotspot/QrBuilder.hpp"

namespace nethub::app::vm {

HotspotViewModel::HotspotViewModel(AppController& controller) : controller_(controller) {
    sub_id_ = controller_.EventBus().Subscribe([this](const nethub::core::NetHubEvent& ev) {
        if (std::holds_alternative<nethub::core::HotspotStatusEvent>(ev) ||
            std::holds_alternative<nethub::core::HotspotClientEvent>(ev)) {
            if (on_updated_) on_updated_();
        }
    });
}

HotspotViewModel::~HotspotViewModel() {
    controller_.EventBus().Unsubscribe(sub_id_);
}

void HotspotViewModel::SetOnUpdated(std::function<void()> callback) {
    on_updated_ = std::move(callback);
}

void HotspotViewModel::ToggleHotspot() {
    controller_.ToggleHotspotAsync();
}

void HotspotViewModel::UpdateConfig(nethub::core::HotspotPreference mode,
                                    const std::string& ssid,
                                    const std::string& password,
                                    int band) {
    controller_.Settings().Update([&](nethub::core::AppSettings& s) {
        s.hotspot_mode = mode;
        s.hotspot_ssid = ssid;
        s.hotspot_password = password;
        s.hotspot_band = (band >= 0 && band <= 3) ? band : 0;
    });
}

nethub::hotspot::HotspotCapabilities HotspotViewModel::Capabilities() const {
    return controller_.Hotspot().CheckCapabilities();
}

nethub::hotspot::HotspotStatus HotspotViewModel::Status() const {
    return controller_.Hotspot().Status();
}

std::string HotspotViewModel::WifiQrSvg() const {
    const auto cfg = controller_.Settings().Get();
    const std::string payload =
        nethub::hotspot::QrBuilder::FormatWifiPayload(cfg.hotspot_ssid, cfg.hotspot_password);
    return nethub::hotspot::QrBuilder::ToSvg(nethub::hotspot::QrBuilder::EncodeMatrix(payload));
}

}  // namespace nethub::app::vm
