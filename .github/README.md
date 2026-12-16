# NetHub

Download manager, FTP server, dan hotspot WiFi dalam satu aplikasi Windows.

**[⬇ Download NetHub untuk Windows](https://github.com/muhamad-bekti-wibowo/NetHub/releases/latest)**

Windows 10 versi 2004 ke atas atau Windows 11, 64-bit.

## Yang bisa dilakukan

- **Download file besar** lewat beberapa koneksi sekaligus, bisa dijeda lalu dilanjutkan.
- **Kirim file antara laptop dan HP** lewat WiFi dengan FTP server. Atur akun, folder, dan izinnya sendiri.
- **Nyalakan hotspot dari laptop**, pilih band 2,4 / 5 / 6 GHz, dan lihat perangkat yang terhubung. Band 2,4 GHz cocok untuk ESP8266 dan ESP32.
- **Tangkap download dari Chrome dan Edge** lewat ekstensi yang ikut terpasang.

## Cara pasang

1. Buka [halaman download](https://github.com/muhamad-bekti-wibowo/NetHub/releases/latest) dan unduh file `NetHub-Setup-….exe`.
2. Jalankan file itu dan setujui permintaan izin admin. Izin ini dipakai untuk memasang aplikasi dan membuka port FTP di Windows Firewall.
3. Kalau muncul "Windows protected your PC", itu karena installer belum ditandatangani secara digital. Pastikan file berasal dari halaman ini, lalu pilih **More info → Run anyway**.

## Yang perlu diketahui

- Hotspot bergantung pada driver WiFi laptop, jadi tidak semua laptop mendukungnya, terutama mode offline.
- Pilihan band hanya berlaku di mode Online.
- Ganti password hotspot bawaan sebelum dipakai.
- FTP tidak terenkripsi. Pakai di jaringan sendiri, jangan di WiFi umum.

Kode sumber dan cara build ada di folder [NetHub](../NetHub). Dibuat oleh Muhamad Bekti Wibowo, [mbektiw.my.id](https://mbektiw.my.id).
