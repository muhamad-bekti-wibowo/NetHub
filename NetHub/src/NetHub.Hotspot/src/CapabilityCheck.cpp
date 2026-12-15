#include "nethub/hotspot/CapabilityCheck.hpp"

#include <Windows.h>
#include <wlanapi.h>
#include <winrt/Windows.Devices.WiFiDirect.h>
#include <winrt/Windows.Foundation.Metadata.h>
#include <winrt/Windows.Networking.Connectivity.h>
#include <winrt/Windows.Networking.NetworkOperators.h>

#include <memory>
#include <sstream>

#pragma comment(lib, "wlanapi.lib")

namespace nethub::hotspot {

namespace {

std::string WideToUtf8(std::wstring_view ws) {
    if (ws.empty()) return {};
    const int len = WideCharToMultiByte(CP_UTF8, 0, ws.data(), static_cast<int>(ws.size()),
                                        nullptr, 0, nullptr, nullptr);
    if (len <= 0) return {};
    std::string out(static_cast<size_t>(len), '\0');
    WideCharToMultiByte(CP_UTF8, 0, ws.data(), static_cast<int>(ws.size()), out.data(), len,
                        nullptr, nullptr);
    return out;
}

void EnsureWinRtInit() {
    try {
        winrt::init_apartment();
    } catch (const winrt::hresult_error&) {
    }
}

struct WlanClientGuard {
    HANDLE handle{nullptr};
    ~WlanClientGuard() {
        if (handle) WlanCloseHandle(handle, nullptr);
    }
};

struct WlanMemDeleter {
    void operator()(void* p) const noexcept {
        if (p) WlanFreeMemory(p);
    }
};

}  // namespace

HotspotCapabilities CapabilityCheck::Probe() {
    EnsureWinRtInit();
    HotspotCapabilities caps;

    // 1. Check physical WLAN adapter via WLAN API
    WlanClientGuard wlan;
    DWORD negotiated = 0;
    if (WlanOpenHandle(2, nullptr, &negotiated, &wlan.handle) == ERROR_SUCCESS) {
        PWLAN_INTERFACE_INFO_LIST raw_list = nullptr;
        if (WlanEnumInterfaces(wlan.handle, nullptr, &raw_list) == ERROR_SUCCESS && raw_list) {
            std::unique_ptr<WLAN_INTERFACE_INFO_LIST, WlanMemDeleter> list(raw_list);
            if (list->dwNumberOfItems > 0) {
                caps.has_wifi_adapter = true;
                caps.wifi_adapter_name = WideToUtf8(list->InterfaceInfo[0].strInterfaceDescription);
            }
        }
    }

    // 2. Check Mobile Hotspot API / internet connection profile
    try {
        using namespace winrt::Windows::Networking::Connectivity;
        using namespace winrt::Windows::Networking::NetworkOperators;
        if (auto profile = NetworkInformation::GetInternetConnectionProfile()) {
            const auto cap =
                NetworkOperatorTetheringManager::GetTetheringCapabilityFromConnectionProfile(profile);
            caps.mobile_hotspot_supported = (cap == TetheringCapability::Enabled);
        } else {
            caps.mobile_hotspot_supported = caps.has_wifi_adapter;
        }
    } catch (...) {
        caps.mobile_hotspot_supported = false;
    }

    // 3. Check Wi-Fi Direct Legacy AP API presence & adapter presence
    try {
        const bool api_ok = winrt::Windows::Foundation::Metadata::ApiInformation::IsTypePresent(
            L"Windows.Devices.WiFiDirect.WiFiDirectAdvertisementPublisher");
        caps.wifi_direct_supported = api_ok && caps.has_wifi_adapter;
    } catch (...) {
        caps.wifi_direct_supported = false;
    }

    std::ostringstream msg;
    if (!caps.has_wifi_adapter) {
        msg << "Adapter Wi-Fi tidak terdeteksi.";
    } else {
        msg << "Adapter: " << caps.wifi_adapter_name
            << " | Mobile Hotspot: " << (caps.mobile_hotspot_supported ? "Siap" : "Terbatas")
            << " | Wi-Fi Direct Offline AP: "
            << (caps.wifi_direct_supported ? "Didukung" : "Tidak didukung");
    }
    caps.diagnostic_message = msg.str();
    return caps;
}

bool CapabilityCheck::HasInternetConnection() {
    EnsureWinRtInit();
    try {
        using namespace winrt::Windows::Networking::Connectivity;
        auto profile = NetworkInformation::GetInternetConnectionProfile();
        if (!profile) {
            return false;
        }
        const auto level = profile.GetNetworkConnectivityLevel();
        return level == NetworkConnectivityLevel::InternetAccess ||
               level == NetworkConnectivityLevel::ConstrainedInternetAccess;
    } catch (...) {
        return false;
    }
}

}  // namespace nethub::hotspot
