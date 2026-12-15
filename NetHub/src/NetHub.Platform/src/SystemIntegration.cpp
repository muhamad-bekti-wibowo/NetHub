#include "nethub/platform/SystemIntegration.hpp"

#include <Windows.h>
#include <shellapi.h>

#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "shell32.lib")

namespace nethub::platform {

namespace {

constexpr const wchar_t* kRunKey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr const wchar_t* kValueName = L"NetHub";

bool RunElevated(const std::filesystem::path& exe_path, const std::wstring& args) {
    SHELLEXECUTEINFOW sei{};
    sei.cbSize = sizeof(sei);
    sei.fMask = SEE_MASK_NOCLOSEPROCESS;
    sei.lpVerb = L"runas";
    sei.lpFile = exe_path.c_str();
    sei.lpParameters = args.c_str();
    sei.nShow = SW_HIDE;

    if (!ShellExecuteExW(&sei)) {
        return false;
    }
    bool ok = false;
    if (sei.hProcess) {
        WaitForSingleObject(sei.hProcess, 15000);
        DWORD exit_code = 1;
        if (GetExitCodeProcess(sei.hProcess, &exit_code)) {
            ok = (exit_code == 0);
        }
        CloseHandle(sei.hProcess);
    }
    return ok;
}

}  // namespace

bool FirewallClient::AddFtpRules(const std::filesystem::path& elevated_exe_path,
                                 uint16_t ftp_port,
                                 uint16_t passive_start,
                                 uint16_t passive_end) {
    const std::wstring args = L"firewall add " + std::to_wstring(ftp_port) + L" " +
                              std::to_wstring(passive_start) + L" " + std::to_wstring(passive_end);
    return RunElevated(elevated_exe_path, args);
}

bool FirewallClient::RemoveFtpRules(const std::filesystem::path& elevated_exe_path) {
    return RunElevated(elevated_exe_path, L"firewall remove");
}

bool Autostart::IsEnabled() {
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunKey, 0, KEY_READ, &key) != ERROR_SUCCESS) {
        return false;
    }
    DWORD type = 0;
    const LONG rc = RegQueryValueExW(key, kValueName, nullptr, &type, nullptr, nullptr);
    RegCloseKey(key);
    return rc == ERROR_SUCCESS;
}

bool Autostart::SetEnabled(bool enabled, const std::filesystem::path& exe_path) {
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunKey, 0, KEY_WRITE, &key) != ERROR_SUCCESS) {
        return false;
    }
    LONG rc = ERROR_SUCCESS;
    if (enabled) {
        const std::wstring cmd = L"\"" + exe_path.wstring() + L"\" --minimized";
        rc = RegSetValueExW(key, kValueName, 0, REG_SZ,
                            reinterpret_cast<const BYTE*>(cmd.c_str()),
                            static_cast<DWORD>((cmd.size() + 1) * sizeof(wchar_t)));
    } else {
        rc = RegDeleteValueW(key, kValueName);
        if (rc == ERROR_FILE_NOT_FOUND) {
            rc = ERROR_SUCCESS;
        }
    }
    RegCloseKey(key);
    return rc == ERROR_SUCCESS;
}

}  // namespace nethub::platform
