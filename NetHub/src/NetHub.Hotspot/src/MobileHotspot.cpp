#include "nethub/hotspot/MobileHotspot.hpp"

#include <Windows.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Networking.Connectivity.h>
#include <winrt/Windows.Networking.NetworkOperators.h>

namespace nethub::hotspot {

namespace {

void EnsureWinRt() {
    try {
        winrt::init_apartment();
    } catch (const winrt::hresult_error&) {
    }
}

winrt::Windows::Networking::NetworkOperators::NetworkOperatorTetheringManager GetManager() {
    using namespace winrt::Windows::Networking::Connectivity;
    using namespace winrt::Windows::Networking::NetworkOperators;
    auto profile = NetworkInformation::GetInternetConnectionProfile();
    if (!profile) {
        return nullptr;
    }
    return NetworkOperatorTetheringManager::CreateFromConnectionProfile(profile);
}

}  // namespace

MobileHotspot::~MobileHotspot() = default;

bool MobileHotspot::Start(std::string_view ssid, std::string_view passphrase, std::string& out_error) {
    EnsureWinRt();
    try {
        using namespace winrt::Windows::Networking::NetworkOperators;
        auto manager = GetManager();
        if (!manager) {
            out_error = "Tidak ada koneksi internet aktif untuk Mobile Hotspot.";
            return false;
        }

        if (passphrase.size() < 8) {
            out_error = "Password hotspot minimal 8 karakter.";
            return false;
        }

        NetworkOperatorTetheringAccessPointConfiguration cfg;
        cfg.Ssid(winrt::to_hstring(ssid));
        cfg.Passphrase(winrt::to_hstring(passphrase));
        manager.ConfigureAccessPointAsync(cfg).get();

        const auto res = manager.StartTetheringAsync().get();
        if (res.Status() != TetheringOperationStatus::Success) {
            out_error = "Gagal menyalakan Mobile Hotspot: " +
                        winrt::to_string(res.AdditionalErrorMessage());
            return false;
        }
        return true;
    } catch (const winrt::hresult_error& ex) {
        out_error = winrt::to_string(ex.message());
        return false;
    }
}

void MobileHotspot::Stop() {
    EnsureWinRt();
    try {
        auto manager = GetManager();
        if (manager &&
            manager.TetheringOperationalState() ==
                winrt::Windows::Networking::NetworkOperators::TetheringOperationalState::On) {
            manager.StopTetheringAsync().get();
        }
    } catch (...) {
    }
}

bool MobileHotspot::IsActive() const {
    EnsureWinRt();
    try {
        auto manager = GetManager();
        return manager &&
               manager.TetheringOperationalState() ==
                   winrt::Windows::Networking::NetworkOperators::TetheringOperationalState::On;
    } catch (...) {
        return false;
    }
}

uint32_t MobileHotspot::ClientCount() const {
    EnsureWinRt();
    try {
        auto manager = GetManager();
        return manager ? manager.ClientCount() : 0;
    } catch (...) {
        return 0;
    }
}

}  // namespace nethub::hotspot
