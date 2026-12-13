#!/usr/bin/env python3
"""DOOM_LFX_TOUCHFIX_V1: touch mati sendiri saat DOOM jalan di Luckfox (layar masih bergerak).
Jalankan dari root repo:  python3 tools/apply_doom_lfx_touchfix.py
Aman dijalankan ulang. Gagal keras jika teks sumber tidak cocok.

Penyebab: task doomLfx memegang lfxMux selama seluruh sesi. loop() utama (core 0) memanggil
backupAutoPoll() (45 dtk setelah boot, lalu tiap 10 mnt) -> SD_MMC==lfxSD -> lfxLock() dgn
portMAX_DELAY -> loop() tertahan selamanya -> sentuhan tidak pernah dibaca lagi.

Perbaikan:
  1. lfx_spi.h  : tambah lfxLockMs(ms); lfx_fs.h lfxOp() tidak menunggu selamanya (FS_ELINK bila timeout)
  2. backup_renphone.ino : backupAutoPoll() ditunda selagi DOOM memegang link (doomIsBusy())
"""
import pathlib, sys
PH = pathlib.Path(__file__).resolve().parent.parent / "firmware/phone"

def patch(fn, old, new, marker):
    p = PH / fn; s = p.read_text(encoding="utf-8")
    if marker in s: print(f"[skip] {fn}"); return
    if s.count(old) != 1: sys.exit(f"GAGAL: teks sumber di {fn} tidak cocok ({s.count(old)}x)")
    p.write_text(s.replace(old, new), encoding="utf-8"); print(f"[ok]   {fn}")

patch("lfx_spi.h",
"static void lfxUnlock() { xSemaphoreGiveRecursive(lfxMux); }\n",
"static void lfxUnlock() { xSemaphoreGiveRecursive(lfxMux); }\n"
"// DOOM_LFX_TOUCHFIX_V1: kunci dengan batas waktu. false = link sedang dipegang task lain (mis. DOOM) -> jangan menggantung loop().\n"
"static bool lfxLockMs(uint32_t ms) { return xSemaphoreTakeRecursive(lfxMux, pdMS_TO_TICKS(ms)) == pdTRUE; }\n",
"lfxLockMs")

patch("lfx_fs.h",
"  lfxLock();\n  int s = fs_call(&lfxCli, &q, &r);",
"  if (!lfxLockMs(300)) return FS_ELINK;   // DOOM_LFX_TOUCHFIX_V1: jangan menunggu selamanya\n  int s = fs_call(&lfxCli, &q, &r);",
"DOOM_LFX_TOUCHFIX_V1")

patch("backup_renphone.ino",
"  if (!sdReady || bkRestartAt) return;\n  uint32_t now = millis();\n  if (next == 0) { next = now + BK_AUTO_FIRST_MS; return; }",
"  if (!sdReady || bkRestartAt) return;\n  if (doomIsBusy()) return;   // DOOM_LFX_TOUCHFIX_V1: link Luckfox dipegang DOOM; coba lagi setelah keluar\n  uint32_t now = millis();\n  if (next == 0) { next = now + BK_AUTO_FIRST_MS; return; }",
"DOOM_LFX_TOUCHFIX_V1")

patch("backup_renphone.ino",
"void backupAutoPoll() {",
"bool doomIsBusy();\nvoid backupAutoPoll() {",
"bool doomIsBusy();")
print("selesai")
