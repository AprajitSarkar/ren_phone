# DOOM: jalan di Luckfox, tampil di ESP32-S3 (Accretion v3)

Layar 320x200 di tengah, SPI link 40 MHz, tanpa suara.

## S3
Arduino IDE: ESP32S3 Dev Module, PSRAM "OPI PSRAM", library LovyanGFX. Flash `s3_doom/`.
Ini menimpa firmware HP; flash ulang firmware HP kalau mau balik.

## Luckfox
1. Di PC (toolchain dari SDK Luckfox):
   `cd luckfox && make CC=arm-rockchip830-linux-uclibcgnueabihf-gcc LDFLAGS=-static`
2. Salin `doom` dan file WAD (DOOM1.WAD shareware atau freedoom1.wad) ke /userdata.
3. `/etc/init.d/S99splfsd stop`
4. `cd /userdata && ./doom -iwad doom1.wad -hs 54`
   (`-hs` = nomor GPIO pin HS di Luckfox; clock default 40000000, ubah dengan `-spihz`)

## Tombol
Kiri atas MENU (Esc). Kiri bawah panah. Kanan atas USE (buka pintu). Kanan bawah FIRE (juga OK di menu).

Gambar terbalik -> ubah `ROT` jadi 3 di s3_doom.ino. Merah/biru tertukar -> set `c.rgb_order = true`.

## Dijalankan dari HP (otomatis, tanpa ADB tiap main)
Syarat sekali pasang (Accretion v3, firmware HP baru):
1. `doom` dan `updater.sh` (versi baru) ada di `/userdata` Luckfox. Bisa lewat ADB sekali, atau lewat
   update Luckfox di HP (rilis `luckfox-latest` membawa `doom` kalau build-nya di CI berhasil).
2. WAD (`doom1.wad` / `freedoom1.wad`, dst) ada di `/userdata/accretion` (folder yang di HP tampil sebagai "SD").
3. Restart updater sekali: `/etc/init.d/S99splfsd stop; /etc/init.d/S99splfsd start`.
   Updater menulis `/userdata/accretion/.update/play.ok` kalau semua siap.

Lalu buka app **DOOM** di HP. Alurnya otomatis:
HP menulis `/.update/PLAY` -> `updater.sh` menghentikan `splfsd`, menjalankan `doom` -> gambar tampil di layar HP ->
keluar dari app (ketuk Back 2x / swipe naik dari bawah) -> HP mengirim `BTN_QUIT`, `doom` berhenti, `splfsd` hidup lagi.
Kalau `play.ok` / WAD di Luckfox tidak ada, app DOOM memakai mode lama (jalan di ESP32).
Tombol baru yang dikirim: OK (ENTER), geser kiri/kanan, lari, peta. Ganti senjata (< >) belum didukung di mode Luckfox.
