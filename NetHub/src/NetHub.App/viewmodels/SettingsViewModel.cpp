#include "SettingsViewModel.hpp"

#include "nethub/platform/SystemIntegration.hpp"

namespace nethub::app::vm {

SettingsViewModel::SettingsViewModel(AppController& controller) : controller_(controller) {}

nethub::core::AppSettings SettingsViewModel::Current() const {
    return controller_.Settings().Get();
}

void SettingsViewModel::Save(const nethub::core::AppSettings& updated) {
    controller_.Settings().Set(updated);
    controller_.Downloads().SetGlobalSpeedLimit(updated.global_speed_limit_bps);
}

bool SettingsViewModel::ApplyAutostart(bool enabled, const std::filesystem::path& exe_path) {
    return nethub::platform::Autostart::SetEnabled(enabled, exe_path);
}

}  // namespace nethub::app::vm
