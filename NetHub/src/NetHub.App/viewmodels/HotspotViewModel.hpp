#pragma once

#include "AppController.hpp"

#include <array>
#include <functional>
#include <string>

namespace nethub::app::vm {

class HotspotViewModel {
public:
    explicit HotspotViewModel(AppController& controller);
    ~HotspotViewModel();

    void SetOnUpdated(std::function<void()> callback);

    void ToggleHotspot();  // runs in the background
    [[nodiscard]] bool IsBusy() const { return controller_.IsHotspotBusy(); }
    void UpdateConfig(nethub::core::HotspotPreference mode,
                      const std::array<nethub::core::HotspotProfile, 4>& profiles,
                      int band);

    [[nodiscard]] nethub::hotspot::HotspotCapabilities Capabilities() const;
    [[nodiscard]] nethub::hotspot::HotspotStatus Status() const;
    [[nodiscard]] std::string WifiQrSvg() const;

private:
    AppController& controller_;
    uint64_t sub_id_{0};
    std::function<void()> on_updated_;
};

}  // namespace nethub::app::vm
