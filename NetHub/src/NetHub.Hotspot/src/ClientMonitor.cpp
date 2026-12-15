#include "nethub/hotspot/ClientMonitor.hpp"

#include <WinSock2.h>
#include <WS2tcpip.h>
#include <iphlpapi.h>
#include <netioapi.h>

#include <algorithm>
#include <cstdio>
#include <memory>
#include <vector>

#pragma comment(lib, "iphlpapi.lib")
#pragma comment(lib, "ws2_32.lib")

namespace nethub::hotspot {

namespace {

struct MibDeleter {
    void operator()(void* p) const noexcept {
        if (p) FreeMibTable(p);
    }
};

std::string FormatMac(const UCHAR* addr, ULONG len) {
    if (!addr || len < 6) return {};
    char buf[32]{};
    std::snprintf(buf, sizeof(buf), "%02X:%02X:%02X:%02X:%02X:%02X",
                  addr[0], addr[1], addr[2], addr[3], addr[4], addr[5]);
    return buf;
}

std::string WideToUtf8(const wchar_t* ws) {
    if (!ws) return {};
    const int len = WideCharToMultiByte(CP_UTF8, 0, ws, -1, nullptr, 0, nullptr, nullptr);
    if (len <= 1) return {};
    std::string out(static_cast<size_t>(len - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, ws, -1, out.data(), len - 1, nullptr, nullptr);
    return out;
}

}  // namespace

std::string ClientMonitor::FindHotspotAdapterIp(bool offline_wifi_direct) {
    ULONG size = 16384;
    std::vector<uint8_t> buffer(size);
    ULONG ret = GetAdaptersAddresses(AF_INET, GAA_FLAG_INCLUDE_PREFIX, nullptr,
                                     reinterpret_cast<PIP_ADAPTER_ADDRESSES>(buffer.data()), &size);
    if (ret == ERROR_BUFFER_OVERFLOW) {
        buffer.resize(size);
        ret = GetAdaptersAddresses(AF_INET, GAA_FLAG_INCLUDE_PREFIX, nullptr,
                                   reinterpret_cast<PIP_ADAPTER_ADDRESSES>(buffer.data()), &size);
    }
    if (ret != NO_ERROR) {
        return offline_wifi_direct ? "" : "192.168.137.1";
    }

    std::string fallback_ip;
    for (auto* aa = reinterpret_cast<PIP_ADAPTER_ADDRESSES>(buffer.data()); aa != nullptr;
         aa = aa->Next) {
        if (aa->OperStatus != IfOperStatusUp) continue;
        if (aa->IfType == IF_TYPE_SOFTWARE_LOOPBACK) continue;

        const std::string desc = WideToUtf8(aa->Description);
        const bool is_wfd_virtual = (desc.find("Wi-Fi Direct Virtual Adapter") != std::string::npos);

        for (auto* ua = aa->FirstUnicastAddress; ua != nullptr; ua = ua->Next) {
            if (!ua->Address.lpSockaddr || ua->Address.lpSockaddr->sa_family != AF_INET) continue;
            char ip_buf[INET_ADDRSTRLEN]{};
            const auto* sin = reinterpret_cast<const sockaddr_in*>(ua->Address.lpSockaddr);
            if (!inet_ntop(AF_INET, &sin->sin_addr, ip_buf, sizeof(ip_buf))) continue;
            std::string ip(ip_buf);
            if (ip.rfind("169.254.", 0) == 0) continue;

            if (is_wfd_virtual) {
                return ip;
            }
            if (!offline_wifi_direct && ip == "192.168.137.1") {
                return ip;
            }
            if (ip.rfind("192.168.137.", 0) == 0) {
                fallback_ip = ip;
            }
        }
    }

    if (!fallback_ip.empty()) {
        return fallback_ip;
    }
    return offline_wifi_direct ? "" : "192.168.137.1";
}

std::string ClientMonitor::FindLanIp() {
    ULONG size = 65536;
    std::vector<uint8_t> buffer(size);
    auto* list = reinterpret_cast<PIP_ADAPTER_ADDRESSES>(buffer.data());
    if (GetAdaptersAddresses(AF_INET, GAA_FLAG_INCLUDE_GATEWAYS, nullptr, list, &size) != NO_ERROR) {
        return "127.0.0.1";
    }
    std::string any;
    for (auto* aa = list; aa != nullptr; aa = aa->Next) {
        if (aa->OperStatus != IfOperStatusUp || aa->IfType == IF_TYPE_SOFTWARE_LOOPBACK) continue;
        for (auto* ua = aa->FirstUnicastAddress; ua != nullptr; ua = ua->Next) {
            const auto* sin = reinterpret_cast<const sockaddr_in*>(ua->Address.lpSockaddr);
            char ip_buf[INET_ADDRSTRLEN]{};
            if (!inet_ntop(AF_INET, &sin->sin_addr, ip_buf, sizeof(ip_buf))) continue;
            const std::string ip(ip_buf);
            if (ip.rfind("169.254.", 0) == 0) continue;
            // A default gateway means a real network, not a virtual (VM, WSL) adapter.
            if (aa->FirstGatewayAddress != nullptr) return ip;
            if (any.empty()) any = ip;
        }
    }
    return any.empty() ? "127.0.0.1" : any;
}

std::vector<ConnectedClient> ClientMonitor::EnumerateClients(std::string_view hotspot_subnet_prefix) {
    std::vector<ConnectedClient> out;
    PMIB_IPNET_TABLE2 raw_table = nullptr;
    if (GetIpNetTable2(AF_INET, &raw_table) != NO_ERROR || !raw_table) {
        return out;
    }
    std::unique_ptr<MIB_IPNET_TABLE2, MibDeleter> table(raw_table);

    const std::string prefix = hotspot_subnet_prefix.empty() ? "192.168.137."
                                                             : std::string(hotspot_subnet_prefix);

    for (ULONG i = 0; i < table->NumEntries; ++i) {
        const auto& row = table->Table[i];
        if (row.State == NlnsUnreachable || row.State == NlnsIncomplete) continue;
        if (row.PhysicalAddressLength < 6) continue;

        char ip_buf[INET_ADDRSTRLEN]{};
        if (!inet_ntop(AF_INET, &row.Address.Ipv4.sin_addr, ip_buf, sizeof(ip_buf))) continue;
        std::string ip(ip_buf);

        if (ip.rfind(prefix, 0) != 0) continue;
        if (ip == prefix + "1" || ip == prefix + "255" || ip == "255.255.255.255") continue;

        ConnectedClient client;
        client.ip_address = ip;
        client.mac_address = FormatMac(row.PhysicalAddress, row.PhysicalAddressLength);

        char host[NI_MAXHOST]{};
        sockaddr_in sa{};
        sa.sin_family = AF_INET;
        sa.sin_addr = row.Address.Ipv4.sin_addr;
        if (getnameinfo(reinterpret_cast<const sockaddr*>(&sa), sizeof(sa), host, sizeof(host),
                        nullptr, 0, NI_NAMEREQD) == 0) {
            client.hostname = host;
        }
        out.push_back(std::move(client));
    }

    return out;
}

}  // namespace nethub::hotspot
