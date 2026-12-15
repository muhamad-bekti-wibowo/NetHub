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

bool HotspotViewModel::ToggleHotspot() {
    if (controller_.Hotspot().Status().active) {
        controller_.StopHotspot();
        return false;
    }
    return controller_.StartHotspotAndSyncFtp();
}

void HotspotViewModel::UpdateConfig(nethub::core::HotspotPreference mode,
                                    const std::string& ssid,
                                    const std::string& password) {
    controller_.Settings().Update([&](nethub::core::AppSettings& s) {
        s.hotspot_mode = mode;
        s.hotspot_ssid = ssid;
        s.hotspot_password = password;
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
