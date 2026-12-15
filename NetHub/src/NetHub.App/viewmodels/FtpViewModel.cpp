#include "FtpViewModel.hpp"

#include "nethub/hotspot/QrBuilder.hpp"

namespace nethub::app::vm {

FtpViewModel::FtpViewModel(AppController& controller) : controller_(controller) {
    sub_id_ = controller_.EventBus().Subscribe([this](const nethub::core::NetHubEvent& ev) {
        if (std::holds_alternative<nethub::core::FtpStatusEvent>(ev) ||
            std::holds_alternative<nethub::core::FtpTransferEvent>(ev)) {
            if (on_updated_) on_updated_();
        }
    });
}

FtpViewModel::~FtpViewModel() {
    controller_.EventBus().Unsubscribe(sub_id_);
}

void FtpViewModel::SetOnUpdated(std::function<void()> callback) {
    on_updated_ = std::move(callback);
}

bool FtpViewModel::ToggleServer() {
    if (controller_.Ftp().IsRunning()) {
        controller_.StopFtp();
        return false;
    }
    return controller_.StartFtpUsingCurrentSettings();
}

bool FtpViewModel::IsRunning() const {
    return controller_.Ftp().IsRunning();
}

uint16_t FtpViewModel::Port() const {
    const uint16_t bound = controller_.Ftp().BoundPort();
    return bound > 0 ? bound : controller_.Settings().Get().ftp_port;
}

std::string FtpViewModel::FtpUrl() const {
    const auto hs = controller_.Hotspot().Status();
    const std::string ip = (hs.active && !hs.ip_address.empty()) ? hs.ip_address : "127.0.0.1";
    return nethub::hotspot::QrBuilder::FormatFtpPayload(ip, Port());
}

std::string FtpViewModel::QrSvg() const {
    return nethub::hotspot::QrBuilder::ToSvg(nethub::hotspot::QrBuilder::EncodeMatrix(FtpUrl()));
}

std::vector<nethub::ftp::FtpUser> FtpViewModel::Users() const {
    return controller_.FtpUsers().ListUsers();
}

bool FtpViewModel::AddOrUpdateUser(const std::string& username,
                                   const std::string& password,
                                   const std::string& root_path,
                                   bool can_read,
                                   bool can_write,
                                   bool can_delete) {
    if (controller_.FtpUsers().GetUser(username).has_value()) {
        if (!password.empty()) {
            controller_.FtpUsers().UpdatePassword(username, password);
        }
        return controller_.FtpUsers().UpdatePermissions(
            username, root_path, can_read, can_write, can_delete, true);
    }
    return controller_.FtpUsers().CreateUser(
        username, password, root_path, can_read, can_write, can_delete);
}

bool FtpViewModel::DeleteUser(const std::string& username) {
    return controller_.FtpUsers().DeleteUser(username);
}

std::vector<nethub::ftp::ActiveFtpSessionInfo> FtpViewModel::ActiveSessions() const {
    return controller_.Ftp().ActiveSessions();
}

std::vector<nethub::ftp::TransferLogEntry> FtpViewModel::TransferLogs() const {
    return controller_.FtpUsers().ListTransferLogs(100);
}

}  // namespace nethub::app::vm
