#!/usr/bin/env python3
"""DOOM_LFX_FPS_V1: tampilkan fps meter di layar saat DOOM jalan di Luckfox.
Jalankan dari root repo:  python3 tools/apply_doom_lfx_fps.py
Aman dijalankan ulang. Gagal keras jika teks sumber tidak cocok.
Jalur Luckfox sebelumnya hanya mencatat fps ke serial. Sekarang digambar di pojok kiri atas
(margin hitam di atas frame), diperbarui 1x/detik. Matikan: #define DOOM_LFX_FPS_HUD 0.
"""
import pathlib, sys
p = pathlib.Path(__file__).resolve().parent.parent / "firmware/phone/doom_renphone.ino"
s = p.read_text(encoding="utf-8")
if "DOOM_LFX_FPS_V1" in s: print("[skip] sudah terpasang"); sys.exit(0)
old = "frames = 0; tFps = now; display.waitDMA(); doomDrawOverlay(); }"
new = """frames = 0; tFps = now; display.waitDMA(); doomDrawOverlay();
#if DOOM_LFX_FPS_HUD   // DOOM_LFX_FPS_V1
          { char fb2[16]; snprintf(fb2, sizeof fb2, "fps %u", (unsigned)shown);
            display.fillRect(4, 4, 56, 12, TFT_BLACK);
            display.setTextSize(1); display.setTextColor(TFT_YELLOW);
            display.setCursor(6, 6); display.print(fb2); }
#endif
        }"""
if s.count(old) != 1: sys.exit(f"GAGAL: teks sumber tidak cocok ({s.count(old)}x)")
s = s.replace(old, new)
a = "static bool doomLfxRun(String& err){"
if s.count(a) != 1: sys.exit("GAGAL: doomLfxRun tidak ditemukan")
s = s.replace(a, "#ifndef DOOM_LFX_FPS_HUD\n#define DOOM_LFX_FPS_HUD 1\n#endif\n" + a)
p.write_text(s, encoding="utf-8"); print("[ok] doom_renphone.ino")
