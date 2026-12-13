// File I/O biasa (pengganti doomgeneric_fs.cpp / w_file_esp32.cpp) + variabel suara yang tetap direferensikan.
#include <stdio.h>
#include <stdlib.h>
#include "w_file.h"
#include "z_zone.h"

FILE* DG_Fopen(const char* path, const char* mode) { return fopen(path, mode); }
int DG_FileExists(const char* path) { FILE* f = fopen(path, "rb"); if (!f) return 0; fclose(f); return 1; }

int use_libsamplerate = 0;
float libsamplerate_scale = 0.65f;

typedef struct { wad_file_t wad; FILE* f; } std_wad_t;
extern wad_file_class_t stdc_wad_file;

static wad_file_t* open_(char* path) {
  FILE* f = fopen(path, "rb");
  if (!f) return NULL;
  std_wad_t* w = Z_Malloc(sizeof *w, PU_STATIC, 0);
  fseek(f, 0, SEEK_END);
  w->wad.file_class = &stdc_wad_file;
  w->wad.mapped = NULL;
  w->wad.length = (unsigned)ftell(f);
  w->f = f;
  return &w->wad;
}
static void close_(wad_file_t* wf) { std_wad_t* w = (std_wad_t*)wf; fclose(w->f); Z_Free(w); }
static size_t read_(wad_file_t* wf, unsigned int off, void* buf, size_t len) {
  std_wad_t* w = (std_wad_t*)wf;
  fseek(w->f, off, SEEK_SET);
  return fread(buf, 1, len, w->f);
}
wad_file_class_t stdc_wad_file = { open_, close_, read_ };

// Fitur khusus ESP32 yang tidak dipakai di Luckfox
void DG_PaletteLoad(const void* playpal) { (void)playpal; }
// DG_MouseTake didefinisikan di dg_luckfox.c (geser-lihat dari layar HP)
