#include "nethub/hotspot/WifiDirectAp.hpp"

#include <Windows.h>
#include <winrt/Windows.Devices.Enumeration.h>
#include <winrt/Windows.Devices.WiFiDirect.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Security.Credentials.h>

#include <mutex>
#include <vector>

namespace nethub::hotspot {

namespace {

void EnsureWinRt() {
    try {
        winrt::init_apartment();
    } catch (const winrt::hresult_error&) {
    }
}

}  // namespace

struct WifiDirectAp::Impl {
    winrt::Windows::Devices::WiFiDirect::WiFiDirectAdvertisementPublisher publisher{nullptr};
    winrt::Windows::Devices::WiFiDirect::WiFiDirectConnectionListener listener{nullptr};
    winrt::event_token conn_token{};
    std::mutex clients_mutex;
    std::vector<winrt::Windows::Devices::WiFiDirect::WiFiDirectDevice> connected_devices;
    bool active{false};
};

WifiDirectAp::WifiDirectAp() : impl_(std::make_unique<Impl>()) {}

WifiDirectAp::~WifiDirectAp() {
    Stop();
}

bool WifiDirectAp::Start(std::string_view ssid, std::string_view passphrase, std::string& out_error) {
    Stop();
    EnsureWinRt();

    if (passphrase.size() < 8) {
        out_error = "Password Wi-Fi Direct minimal 8 karakter.";
        return false;
    }

    try {
        using namespace winrt::Windows::Devices::WiFiDirect;
        using namespace winrt::Windows::Security::Credentials;

        impl_->publisher = WiFiDirectAdvertisementPublisher();
        auto adv = impl_->publisher.Advertisement();
        adv.ListenStateDiscoverability(WiFiDirectAdvertisementListenStateDiscoverability::Intensive);
        adv.IsAutonomousGroupOwnerEnabled(true);

        auto legacy = adv.LegacySettings();
        legacy.IsEnabled(true);
        legacy.Ssid(winrt::to_hstring(ssid));

        PasswordCredential cred;
        cred.Password(winrt::to_hstring(passphrase));
        legacy.Passphrase(cred);

        impl_->listener = WiFiDirectConnectionListener();
        impl_->conn_token = impl_->listener.ConnectionRequested(
            [this](WiFiDirectConnectionListener const&, WiFiDirectConnectionRequestedEventArgs const& args) {
                try {
                    auto req = args.GetConnectionRequest();
                    auto dev = WiFiDirectDevice::FromIdAsync(req.DeviceInformation().Id()).get();
                    if (dev) {
                        std::scoped_lock lock(impl_->clients_mutex);
                        impl_->connected_devices.push_back(dev);
                    }
                } catch (...) {
                }
            });

        impl_->publisher.Start();
        // Start() is asynchronous: give the driver up to 5 s to leave "Created".
        for (int i = 0; i < 50 && impl_->publisher.Status() ==
                                      WiFiDirectAdvertisementPublisherStatus::Created; ++i) {
            Sleep(100);
        }
        if (impl_->publisher.Status() != WiFiDirectAdvertisementPublisherStatus::Started) {
            out_error = "Wi-Fi Direct AP gagal dimulai (cek dukungan driver Wi-Fi Direct).";
            Stop();
            return false;
        }

        impl_->active = true;
        return true;
    } catch (const winrt::hresult_error& ex) {
        out_error = winrt::to_string(ex.message());
        Stop();
        return false;
    }
}

void WifiDirectAp::Stop() {
    EnsureWinRt();
    try {
        if (impl_->listener && impl_->conn_token.value != 0) {
            impl_->listener.ConnectionRequested(impl_->conn_token);
            impl_->conn_token.value = 0;
        }
        if (impl_->publisher) {
            impl_->publisher.Stop();
        }
    } catch (...) {
    }
    {
        std::scoped_lock lock(impl_->clients_mutex);
        impl_->connected_devices.clear();
    }
    impl_->listener = nullptr;
    impl_->publisher = nullptr;
    impl_->active = false;
}

bool WifiDirectAp::IsActive() const noexcept {
    return impl_->active;
}

}  // namespace nethub::hotspot
