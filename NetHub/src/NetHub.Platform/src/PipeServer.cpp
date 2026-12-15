#include "nethub/platform/PipeServer.hpp"

#include <Windows.h>
#include <array>
#include <string>

namespace nethub::platform {

PipeServer::PipeServer(std::wstring pipe_name) : pipe_name_(std::move(pipe_name)) {}

PipeServer::~PipeServer() {
    Stop();
}

bool PipeServer::Start(MessageHandler handler) {
    Stop();
    handler_ = std::move(handler);
    running_ = true;
    thread_ = std::thread(&PipeServer::ServerLoop, this);
    return true;
}

void PipeServer::Stop() {
    if (!running_.exchange(false)) {
        return;
    }
    // Wake ConnectNamedPipe by opening and immediately closing a dummy client handle.
    HANDLE wake = CreateFileW(pipe_name_.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr,
                              OPEN_EXISTING, 0, nullptr);
    if (wake != INVALID_HANDLE_VALUE) {
        CloseHandle(wake);
    }
    if (thread_.joinable()) {
        thread_.join();
    }
}

void PipeServer::ServerLoop() {
    while (running_) {
        HANDLE pipe = CreateNamedPipeW(
            pipe_name_.c_str(),
            PIPE_ACCESS_DUPLEX,
            PIPE_TYPE_MESSAGE | PIPE_READMODE_MESSAGE | PIPE_WAIT,
            PIPE_UNLIMITED_INSTANCES,
            16384,
            16384,
            0,
            nullptr);
        if (pipe == INVALID_HANDLE_VALUE) {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
            continue;
        }

        const BOOL connected = ConnectNamedPipe(pipe, nullptr)
                                   ? TRUE
                                   : (GetLastError() == ERROR_PIPE_CONNECTED);
        if (!running_) {
            CloseHandle(pipe);
            break;
        }

        if (connected) {
            std::array<char, 16384> buf{};
            std::string request;
            bool complete = false;
            while (request.size() <= 1024 * 1024) {
                DWORD bytes_read = 0;
                const BOOL ok = ReadFile(pipe, buf.data(), static_cast<DWORD>(buf.size()),
                                         &bytes_read, nullptr);
                const DWORD error = ok ? ERROR_SUCCESS : GetLastError();
                request.append(buf.data(), bytes_read);
                if (ok) {
                    complete = true;
                    break;
                }
                if (error != ERROR_MORE_DATA) break;
            }
            if (complete && !request.empty()) {
                std::string resp = R"({"ok":false})";
                if (handler_) {
                    resp = handler_(request);
                }
                DWORD bytes_written = 0;
                WriteFile(pipe, resp.data(), static_cast<DWORD>(resp.size()), &bytes_written,
                          nullptr);
                FlushFileBuffers(pipe);
            }
            DisconnectNamedPipe(pipe);
        }
        CloseHandle(pipe);
    }
}

}  // namespace nethub::platform
