#include "pch.h"
#include "FtpPage.xaml.h"
#if __has_include("FtpPage.g.cpp")
#include "FtpPage.g.cpp"
#endif

#include "App.xaml.h"
#include "QrView.hpp"

using namespace winrt;
using namespace Microsoft::UI::Xaml;

namespace winrt::NetHubApp::implementation {

FtpPage::FtpPage() {
    InitializeComponent();
    vm_ = std::make_unique<nethub::app::vm::FtpViewModel>(App::Controller());
    vm_->SetOnUpdated([weak = get_weak()]() {
        if (auto self = weak.get()) {
            self->DispatcherQueue().TryEnqueue([weak]() {
                if (auto s = weak.get()) s->RefreshUi();
            });
        }
    });
    UserRootInput().Text(to_hstring(App::Controller().Settings().Get().download_dir));
    RefreshUi();
}

void FtpPage::RefreshUi() {
    const bool running = vm_->IsRunning();
    ToggleServerButton().Content(box_value(running ? L"Hentikan FTP Server" : L"Mulai FTP Server"));
    ServerStatusText().Text(running ? L"Status: Aktif" : L"Status: Berhenti");
    FtpUrlText().Text(to_hstring("URL: " + vm_->FtpUrl()));
    nethub::app::DrawQr(FtpQrCanvas(), running ? vm_->FtpUrl() : std::string{});

    const int32_t index = UsersList().SelectedIndex();
    const std::string selected =
        index >= 0 && static_cast<size_t>(index) < user_names_.size()
            ? user_names_[static_cast<size_t>(index)] : std::string{};
    UsersList().Items().Clear();
    user_names_.clear();
    for (const auto& u : vm_->Users()) {
        const std::string line = u.username + " -> " + u.root_path + " [" +
                                 (u.can_read ? "R" : "") + (u.can_write ? "W" : "") +
                                 (u.can_delete ? "D" : "") + "]" +
                                 (u.enabled ? "" : " (nonaktif, simpan password baru)");
        UsersList().Items().Append(box_value(to_hstring(line)));
        user_names_.push_back(u.username);
        if (u.username == selected) {
            UsersList().SelectedIndex(static_cast<int32_t>(user_names_.size()) - 1);
        }
    }
    UsersHintText().Text(user_names_.empty()
                             ? L"Belum ada akun. Buat akun dulu agar bisa login FTP." : L"");

    SessionsList().Items().Clear();
    for (const auto& s : vm_->ActiveSessions()) {
        const std::string line =
            "#" + std::to_string(s.session_id) + " " + s.client_ip + " (" + s.username + ") " + s.current_dir;
        SessionsList().Items().Append(box_value(to_hstring(line)));
    }

    TransferLogList().Items().Clear();
    for (const auto& l : vm_->TransferLogs()) {
        const std::string line =
            l.username + " " + l.action + " " + l.remote_path + " (" + std::to_string(l.bytes) + " B)";
        TransferLogList().Items().Append(box_value(to_hstring(line)));
    }
}

void FtpPage::ToggleServerButton_Click(Windows::Foundation::IInspectable const&, RoutedEventArgs const&) {
    vm_->ToggleServer();
    RefreshUi();
}

void FtpPage::DeleteUserButton_Click(Windows::Foundation::IInspectable const&, RoutedEventArgs const&) {
    const int32_t index = UsersList().SelectedIndex();
    if (index < 0 || static_cast<size_t>(index) >= user_names_.size()) return;
    vm_->DeleteUser(user_names_[static_cast<size_t>(index)]);
    RefreshUi();
}

void FtpPage::SaveUserButton_Click(Windows::Foundation::IInspectable const&, RoutedEventArgs const&) {
    // Hasil penyimpanan selalu ditampilkan, supaya akun yang gagal tersimpan tidak terlihat "berhasil".
    std::wstring message;
    try {
        const std::string user = to_string(UserNameInput().Text());
        const std::string pass = to_string(UserPassInput().Password());
        const std::string root = to_string(UserRootInput().Text());
        if (user.empty() || root.empty()) {
            message = L"Isi username dan root folder dulu.";
        } else if (pass.empty() && !App::Controller().FtpUsers().GetUser(user).has_value()) {
            message = L"Akun baru wajib diberi password.";
        } else if (pass.size() < 4 && !pass.empty()) {
            message = L"Password terlalu pendek (minimal 4 karakter).";
        } else {
            const bool ok = vm_->AddOrUpdateUser(
                user, pass, root,
                unbox_value_or<bool>(ReadCheck().IsChecked(), true),
                unbox_value_or<bool>(WriteCheck().IsChecked(), false),
                unbox_value_or<bool>(DeleteCheck().IsChecked(), false));
            message = ok ? (L"Akun '" + to_hstring(user) + L"' tersimpan dan aktif.").c_str()
                         : L"Gagal menyimpan akun (lihat log).";
            if (ok) UserPassInput().Password(L"");
        }
    } catch (const hresult_error& e) {
        App::Controller().Logger().Error("FTP", "Simpan akun gagal: " + to_string(e.message()));
        message = L"Gagal menyimpan akun: " + std::wstring(e.message().c_str());
    } catch (const std::exception& e) {
        App::Controller().Logger().Error("FTP", std::string("Simpan akun gagal: ") + e.what());
        message = L"Gagal menyimpan akun (lihat log).";
    }
    RefreshUi();
    UsersHintText().Text(message);
}

}  // namespace winrt::NetHubApp::implementation
