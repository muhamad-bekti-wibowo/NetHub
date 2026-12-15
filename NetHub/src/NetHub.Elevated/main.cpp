#include <Windows.h>
#include <comdef.h>
#include <netfw.h>

#include <cstdlib>
#include <iostream>
#include <string>

#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "oleaut32.lib")

namespace {

constexpr const wchar_t* kRuleFtp = L"NetHub FTP Server";
constexpr const wchar_t* kRulePassive = L"NetHub FTP Passive";

struct ComInit {
    HRESULT hr{E_FAIL};
    ComInit() { hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED); }
    ~ComInit() {
        if (SUCCEEDED(hr)) CoUninitialize();
    }
};

template <typename T>
struct ComPtr {
    T* ptr{nullptr};
    ~ComPtr() {
        if (ptr) ptr->Release();
    }
    T** operator&() { return &ptr; }
    T* operator->() const { return ptr; }
    explicit operator bool() const { return ptr != nullptr; }
};

bool RemoveRule(INetFwRules* rules, const wchar_t* name) {
    BSTR bname = SysAllocString(name);
    const HRESULT hr = rules->Remove(bname);
    SysFreeString(bname);
    return SUCCEEDED(hr) || hr == HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND);
}

bool AddInboundTcpRule(INetFwRules* rules, const wchar_t* name, const std::wstring& ports) {
    RemoveRule(rules, name);

    ComPtr<INetFwRule> rule;
    if (FAILED(CoCreateInstance(__uuidof(NetFwRule), nullptr, CLSCTX_INPROC_SERVER,
                                __uuidof(INetFwRule), reinterpret_cast<void**>(&rule)))) {
        return false;
    }

    BSTR bname = SysAllocString(name);
    BSTR bdesc = SysAllocString(L"Allow incoming NetHub FTP traffic");
    BSTR bports = SysAllocString(ports.c_str());

    rule->put_Name(bname);
    rule->put_Description(bdesc);
    rule->put_Protocol(NET_FW_IP_PROTOCOL_TCP);
    rule->put_LocalPorts(bports);
    rule->put_Direction(NET_FW_RULE_DIR_IN);
    rule->put_Action(NET_FW_ACTION_ALLOW);
    // Hotspot networks are often "Public", so allow all profiles but only the local subnet.
    BSTR bremote = SysAllocString(L"LocalSubnet");
    rule->put_RemoteAddresses(bremote);
    SysFreeString(bremote);
    rule->put_Profiles(NET_FW_PROFILE2_ALL);
    rule->put_Enabled(VARIANT_TRUE);

    const HRESULT hr = rules->Add(rule.ptr);

    SysFreeString(bname);
    SysFreeString(bdesc);
    SysFreeString(bports);
    return SUCCEEDED(hr);
}

}  // namespace

int wmain(int argc, wchar_t* argv[]) {
    if (argc < 3 || std::wstring_view(argv[1]) != L"firewall") {
        std::wcerr << L"Usage: NetHub.Elevated firewall add <port> [<pasv_start> <pasv_end>] | remove\n";
        return 1;
    }

    ComInit com;
    if (FAILED(com.hr)) {
        return 2;
    }

    ComPtr<INetFwPolicy2> policy;
    if (FAILED(CoCreateInstance(__uuidof(NetFwPolicy2), nullptr, CLSCTX_INPROC_SERVER,
                                __uuidof(INetFwPolicy2), reinterpret_cast<void**>(&policy)))) {
        return 3;
    }

    ComPtr<INetFwRules> rules;
    if (FAILED(policy->get_Rules(&rules)) || !rules) {
        return 4;
    }

    const std::wstring_view action(argv[2]);
    if (action == L"remove") {
        const bool ok1 = RemoveRule(rules.ptr, kRuleFtp);
        const bool ok2 = RemoveRule(rules.ptr, kRulePassive);
        return (ok1 && ok2) ? 0 : 5;
    }

    if (action == L"add" && argc >= 4) {
        const int ftp_port = _wtoi(argv[3]);
        if (ftp_port <= 0 || ftp_port > 65535) {
            return 6;
        }
        if (!AddInboundTcpRule(rules.ptr, kRuleFtp, std::to_wstring(ftp_port))) {
            return 7;
        }
        if (argc >= 6) {
            const int p_start = _wtoi(argv[4]);
            const int p_end = _wtoi(argv[5]);
            if (p_start > 0 && p_end >= p_start && p_end <= 65535) {
                const std::wstring range =
                    std::to_wstring(p_start) + L"-" + std::to_wstring(p_end);
                if (!AddInboundTcpRule(rules.ptr, kRulePassive, range)) {
                    return 8;
                }
            }
        }
        return 0;
    }

    return 1;
}
