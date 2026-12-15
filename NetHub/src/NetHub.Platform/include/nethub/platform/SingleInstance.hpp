#pragma once

#include <string>
#include <string_view>

namespace nethub::platform {

class SingleInstance {
public:
    explicit SingleInstance(std::wstring mutex_name = L"NetHub_SingleInstance_Mutex");
    ~SingleInstance();

    SingleInstance(const SingleInstance&) = delete;
    SingleInstance& operator=(const SingleInstance&) = delete;

    [[nodiscard]] bool TryAcquirePrimary();
    [[nodiscard]] static bool ForwardPayloadToPrimary(std::string_view json_payload,
                                                      std::string& out_response);

private:
    std::wstring mutex_name_;
    void* mutex_handle_{nullptr};
    bool is_primary_{false};
};

}  // namespace nethub::platform
