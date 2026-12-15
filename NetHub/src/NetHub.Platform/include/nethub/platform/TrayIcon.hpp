#pragma once

#include <functional>
#include <string>

namespace nethub::platform {

class TrayIcon {
public:
    struct Callbacks {
        std::function<void()> on_open;
        std::function<void()> on_pause_all;
        std::function<void()> on_toggle_hotspot;
        std::function<void()> on_exit;
    };

    TrayIcon() = default;
    ~TrayIcon();

    TrayIcon(const TrayIcon&) = delete;
    TrayIcon& operator=(const TrayIcon&) = delete;

    bool Create(void* owner_hwnd, const std::wstring& tooltip, Callbacks callbacks);
    void Destroy();
    void UpdateTooltip(const std::wstring& tooltip);

    // Call from the owner window WndProc for tray callback messages.
    bool HandleWindowMessage(unsigned int msg, unsigned long long wparam, long long lparam);

    static constexpr unsigned int kCallbackMessage = 0x8000 + 42;  // WM_APP + 42

private:
    void ShowContextMenu();

    void* hwnd_{nullptr};
    Callbacks callbacks_;
    bool created_{false};
};

}  // namespace nethub::platform
