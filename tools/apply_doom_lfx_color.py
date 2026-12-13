#!/usr/bin/env python3
"""DOOM_LFX_COLOR_V1: warna gambar DOOM-di-Luckfox merah<->biru tertukar.
Jalankan dari root repo:  python3 tools/apply_doom_lfx_color.py
Aman dijalankan ulang. Gagal keras jika teks sumber tidak cocok.
Palet dari Luckfox urutan BGR565 relatif ke layar; ditukar R/B sekali per frame (bukan per piksel).
Bila ternyata jadi salah, ubah DOOM_LFX_SWAP_RB ke 0 (overlay tombol tidak terpengaruh).
"""
import pathlib, sys
p = pathlib.Path(__file__).resolve().parent.parent / "firmware/phone/doom_renphone.ino"
s = p.read_text(encoding="utf-8")
if "DOOM_LFX_COLOR_V1" in s: print("[skip] sudah terpasang"); sys.exit(0)

def rep(old, new):
    global s
    if s.count(old) != 1: sys.exit(f"GAGAL: teks tidak cocok ({s.count(old)}x): {old[:50]!r}")
    s = s.replace(old, new)

rep("static bool doomLfxRun(String& err){",
"#ifndef DOOM_LFX_SWAP_RB\n#define DOOM_LFX_SWAP_RB 1   // DOOM_LFX_COLOR_V1\n#endif\nstatic bool doomLfxRun(String& err){")
rep("  static uint16_t pal[256];\n  bool played = false;",
"  static uint16_t pal[256];\n  static uint16_t palx[256];   // DOOM_LFX_COLOR_V1: palet siap tampil (R/B sudah ditukar)\n  bool played = false;")
rep("      if(last) havePal = true;",
"""      if(last){
        havePal = true;
        for(int k = 0; k < 256; k++){
          uint16_t v = pal[k];
#if DOOM_LFX_SWAP_RB
          v = (uint16_t)(((v & 0x1F) << 11) | (v & 0x07E0) | (v >> 11));
#endif
          palx[k] = __builtin_bswap16(v);
        }
      }""")
rep("d[i] = __builtin_bswap16(pal[src[i]]);", "d[i] = palx[src[i]];")
p.write_text(s, encoding="utf-8"); print("[ok] doom_renphone.ino")
