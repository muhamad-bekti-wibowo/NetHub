#pragma once

#include <atomic>
#include <functional>
#include <string>
#include <string_view>
#include <thread>

namespace nethub::platform {

class PipeServer {
public:
    using MessageHandler = std::function<std::string(std::string_view request_json)>;

    explicit PipeServer(std::wstring pipe_name = L"\\\\.\\pipe\\NetHub_Ipc");
    ~PipeServer();

    PipeServer(const PipeServer&) = delete;
    PipeServer& operator=(const PipeServer&) = delete;

    bool Start(MessageHandler handler);
    void Stop();

private:
    void ServerLoop();

    std::wstring pipe_name_;
    MessageHandler handler_;
    std::atomic<bool> running_{false};
    std::thread thread_;
};

}  // namespace nethub::platform
