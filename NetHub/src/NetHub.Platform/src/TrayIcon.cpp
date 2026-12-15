#include "nethub/platform/TrayIcon.hpp"

#include <Windows.h>
#include <shellapi.h>

#pragma comment(lib, "shell32.lib")

namespace nethub::platform {

namespace {

constexpr UINT kTrayIconId = 1001;
constexpr UINT kMenuOpen = 2001;
constexpr UINT kMenuPauseAll = 2002;
constexpr UINT kMenuToggleHotspot = 2003;
constexpr UINT kMenuExit = 2004;

}  // namespace

TrayIcon::~TrayIcon() {
    Destroy();
}

bool TrayIcon::Create(void* owner_hwnd, const std::wstring& tooltip, Callbacks callbacks) {
    Destroy();
    hwnd_ = owner_hwnd;
    callbacks_ = std::move(callbacks);

    NOTIFYICONDATAW nid{};
    nid.cbSize = sizeof(nid);
    nid.hWnd = static_cast<HWND>(hwnd_);
    nid.uID = kTrayIconId;
    nid.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    nid.uCallbackMessage = kCallbackMessage;
    nid.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    wcsncpy_s(nid.szTip, tooltip.c_str(), _TRUNCATE);

    created_ = Shell_NotifyIconW(NIM_ADD, &nid) != FALSE;
    return created_;
}

void TrayIcon::Destroy() {
    if (!created_ || hwnd_ == nullptr) {
        return;
    }
    NOTIFYICONDATAW nid{};
    nid.cbSize = sizeof(nid);
    nid.hWnd = static_cast<HWND>(hwnd_);
    nid.uID = kTrayIconId;
    Shell_NotifyIconW(NIM_DELETE, &nid);
    created_ = false;
    hwnd_ = nullptr;
}

void TrayIcon::UpdateTooltip(const std::wstring& tooltip) {
    if (!created_ || hwnd_ == nullptr) return;
    NOTIFYICONDATAW nid{};
    nid.cbSize = sizeof(nid);
    nid.hWnd = static_cast<HWND>(hwnd_);
    nid.uID = kTrayIconId;
    nid.uFlags = NIF_TIP;
    wcsncpy_s(nid.szTip, tooltip.c_str(), _TRUNCATE);
    Shell_NotifyIconW(NIM_MODIFY, &nid);
}

bool TrayIcon::HandleWindowMessage(unsigned int msg,
                                   unsigned long long wparam,
                                   long long lparam) {
    if (msg == kCallbackMessage) {
        const UINT event_id = LOWORD(static_cast<DWORD>(lparam));
        if (event_id == WM_LBUTTONDBLCLK || event_id == WM_LBUTTONUP) {
            if (callbacks_.on_open) callbacks_.on_open();
            return true;
        }
        if (event_id == WM_RBUTTONUP || event_id == WM_CONTEXTMENU) {
            ShowContextMenu();
            return true;
        }
        return false;
    }

    if (msg == WM_COMMAND) {
        switch (LOWORD(static_cast<DWORD>(wparam))) {
            case kMenuOpen:
                if (callbacks_.on_open) callbacks_.on_open();
                return true;
            case kMenuPauseAll:
                if (callbacks_.on_pause_all) callbacks_.on_pause_all();
                return true;
            case kMenuToggleHotspot:
                if (callbacks_.on_toggle_hotspot) callbacks_.on_toggle_hotspot();
                return true;
            case kMenuExit:
                if (callbacks_.on_exit) callbacks_.on_exit();
                return true;
            default:
                break;
        }
    }
    return false;
}

void TrayIcon::ShowContextMenu() {
    if (!hwnd_) return;
    HMENU menu = CreatePopupMenu();
    if (!menu) return;

    AppendMenuW(menu, MF_STRING, kMenuOpen, L"Buka NetHub");
    AppendMenuW(menu, MF_STRING, kMenuPauseAll, L"Pause Semua Download");
    AppendMenuW(menu, MF_STRING, kMenuToggleHotspot, L"Toggle Hotspot");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, kMenuExit, L"Keluar");

    POINT pt{};
    GetCursorPos(&pt);
    SetForegroundWindow(static_cast<HWND>(hwnd_));
    TrackPopupMenu(menu, TPM_RIGHTBUTTON, pt.x, pt.y, 0, static_cast<HWND>(hwnd_), nullptr);
    PostMessageW(static_cast<HWND>(hwnd_), WM_NULL, 0, 0);
    DestroyMenu(menu);
}

}  // namespace nethub::platform
