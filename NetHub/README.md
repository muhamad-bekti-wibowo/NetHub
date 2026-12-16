# NetHub — Download Manager + FTP Server + Hotspot WiFi

Aplikasi desktop Windows C++20 / C++/WinRT buatan **Muhamad Bekti Wibowo** (`mbektiw.my.id`).

**[⬇ Download installer](https://github.com/muhamad-bekti-wibowo/NetHub/releases/latest)** untuk Windows 10/11 64-bit. Bagian di bawah ini untuk yang ingin membangun dari kode sumber.

## Struktur Folder
- `src/NetHub.Core` — Settings JSON, SQLite3 wrapper + migrasi, EventBus, Logger harian, Paths, AppInfo
- `src/NetHub.Download` — Multi-segment HTTP/HTTPS engine (`libcurl` + Schannel), segmentasi dinamis, `OVERLAPPED` FileWriter `.part`, token-bucket rate limiter, SQLite resume store, kategorisasi file
- `src/NetHub.Ftp` — FTP server di atas standalone Asio (`USER/PASS`, `PASV/EPSV/PORT/EPRT`, `REST/RETR/STOR/APPE`, `LIST/NLST/MLSD/MLST`, `MKD/RMD/DELE/RNFR/RNTO`, `SIZE/MDTM/FEAT/OPTS UTF8`), `VirtualFs`, `UserStore` (PBKDF2 via Windows CNG), mDNS `_ftp._tcp.local`
- `src/NetHub.Hotspot` — `MobileHotspot` (`NetworkOperatorTetheringManager`), `WifiDirectAp` (`WiFiDirectAdvertisementPublisher` mode offline), `CapabilityCheck`, `ClientMonitor`, `QrBuilder`
- `src/NetHub.Platform` — `SingleInstance`, `PipeServer`, `TrayIcon` (`Shell_NotifyIconW`), `FirewallClient`, `Autostart`
- `src/NetHub.App` — Aplikasi GUI WinUI 3 (C++/WinRT, unpackaged)
- `src/NetHub.Elevated` — Helper admin untuk Windows Firewall (`INetFwPolicy2`)
- `src/NetHub.BrowserHost` — Native Messaging Host untuk ekstensi Chrome/Edge
- `extension/` — Ekstensi Chrome/Edge Manifest V3
- `tests/` — Unit test & integration test (GoogleTest + local HTTP range server + live FTP test) + fuzz target
- `installer/` — Skrip Inno Setup (`NetHub.iss`) & manifest native messaging host

## Prasyarat Build
1. Visual Studio 2022/2026 dengan workload **Desktop development with C++** dan Windows 10/11 SDK (`10.0.26100.0`).
2. `vcpkg` (termasuk dalam Visual Studio).
3. Untuk installer: [Inno Setup 6](https://jrsoftware.org/isinfo.php).

## Langkah Build & Tes
```powershell
# 1. Install dependensi C++ via vcpkg manifest
vcpkg install --triplet=x64-windows-static

# 2. Build library, helper exe, dan unit/integration tests
msbuild NetHub.sln /p:Configuration=Release /p:Platform=x64

# 3. Jalankan tes otomatis
.\out\x64\Release\NetHub.Tests.exe

# 4. Restore & build WinUI 3 GUI app
msbuild src\NetHub.App\NetHub.App.vcxproj /t:Restore /p:Configuration=Release /p:Platform=x64
msbuild src\NetHub.App\NetHub.App.vcxproj /p:Configuration=Release /p:Platform=x64
```
