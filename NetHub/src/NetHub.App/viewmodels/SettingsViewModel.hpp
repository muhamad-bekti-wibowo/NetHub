#pragma once

#include "AppController.hpp"

namespace nethub::app::vm {

class SettingsViewModel {
public:
    explicit SettingsViewModel(AppController& controller);

    [[nodiscard]] nethub::core::AppSettings Current() const;
    void Save(const nethub::core::AppSettings& updated);
    [[nodiscard]] bool ApplyAutostart(bool enabled, const std::filesystem::path& exe_path);

private:
    AppController& controller_;
};

}  // namespace nethub::app::vm
