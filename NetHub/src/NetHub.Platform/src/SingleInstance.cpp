#include "nethub/platform/SingleInstance.hpp"

#include <Windows.h>
#include <array>

namespace nethub::platform {

SingleInstance::SingleInstance(std::wstring mutex_name)
    : mutex_name_(std::move(mutex_name)) {}

SingleInstance::~SingleInstance() {
    if (mutex_handle_ != nullptr) {
        if (is_primary_) {
            ReleaseMutex(static_cast<HANDLE>(mutex_handle_));
        }
        CloseHandle(static_cast<HANDLE>(mutex_handle_));
        mutex_handle_ = nullptr;
    }
}

bool SingleInstance::TryAcquirePrimary() {
    HANDLE h = CreateMutexW(nullptr, TRUE, mutex_name_.c_str());
    if (h == nullptr) {
        return false;
    }
    const DWORD err = GetLastError();
    mutex_handle_ = h;
    is_primary_ = (err != ERROR_ALREADY_EXISTS);
    return is_primary_;
}

bool SingleInstance::ForwardPayloadToPrimary(std::string_view json_payload,
                                             std::string& out_response) {
    out_response.clear();
    if (!WaitNamedPipeW(L"\\\\.\\pipe\\NetHub_Ipc", 2000)) {
        return false;
    }
    HANDLE pipe = CreateFileW(
        L"\\\\.\\pipe\\NetHub_Ipc",
        GENERIC_READ | GENERIC_WRITE,
        0,
        nullptr,
        OPEN_EXISTING,
        0,
        nullptr);
    if (pipe == INVALID_HANDLE_VALUE) {
        return false;
    }

    DWORD mode = PIPE_READMODE_MESSAGE;
    SetNamedPipeHandleState(pipe, &mode, nullptr, nullptr);

    DWORD written = 0;
    const BOOL w_ok = WriteFile(pipe, json_payload.data(),
                                static_cast<DWORD>(json_payload.size()), &written, nullptr);
    if (!w_ok) {
        CloseHandle(pipe);
        return false;
    }

    std::array<char, 8192> buf{};
    DWORD read_bytes = 0;
    if (ReadFile(pipe, buf.data(), static_cast<DWORD>(buf.size()), &read_bytes, nullptr)) {
        out_response.assign(buf.data(), read_bytes);
    }
    CloseHandle(pipe);
    return true;
}

}  // namespace nethub::platform
