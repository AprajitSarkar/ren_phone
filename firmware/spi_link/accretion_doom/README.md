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
