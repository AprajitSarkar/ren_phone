// Simulasi pengirim frame jarang (luckfox/vtx.h) terhadap layar HP: pengirim asli + SPI palsu. Jalankan: ./tests/vtx_sparse/run.sh
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <stdint.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <linux/spi/spidev.h>
static int mock_ioctl(int fd, unsigned long req, ...);
#define ioctl mock_ioctl
#include "vtx.h"

// ---- S3/HP simulasi: gambar blok saat tiba, palet baru dipakai setelah paket terakhir (sama dengan doomLfxRun) ----
static uint16_t disp[VF_W*VF_H], palx[256];
static int sim_fail_pct, sim_silent_pct, sim_caps = 3, sim_dx = 0;
static unsigned sim_pk_total;
static int mock_ioctl(int fd, unsigned long req, ...) {
  (void)fd; (void)req;
  // argumen kedua = struct spi_ioc_transfer*
  __builtin_va_list ap; __builtin_va_start(ap, req);
  struct spi_ioc_transfer* tr = __builtin_va_arg(ap, struct spi_ioc_transfer*); __builtin_va_end(ap);
  if (rand() % 100 < sim_fail_pct) return -1;                       // SPI error -> vtx_send gagal
  const uint8_t* t = (const uint8_t*)(uintptr_t)tr->tx_buf; uint8_t* r = (uint8_t*)(uintptr_t)tr->rx_buf;
  sl_hdr_t h; int ok = (sl_open(t, &h) == SL_OK && h.type == SL_T_VIDEO);
  if (ok && rand() % 100 >= sim_silent_pct) {                       // kalau "silent": paket hilang di sisi S3 tanpa kabar
    const uint8_t* p = t + SL_HDR; int idx = p[2], y = sl_get16(p+4), n = sl_get16(p+6);
    int last = (idx == VF_PKTS-1);
    if (last) for (int c = 0; c < 256; c++) palx[c] = sl_get16(p + VF_HDR + n*VF_W + c*2);
    const uint8_t* src = p + VF_HDR;
    for (int i = 0; i < n*VF_W; i++) disp[y*VF_W + i] = palx[src[i]];
  }
  sim_pk_total++;
  memset(r, 0, SL_FRAME);
  sl_put16(r+SL_HDR, 0); sl_put16(r+SL_HDR+2, 30); sl_put32(r+SL_HDR+4, 0);
  int len = 8; if (sim_caps >= 0) { sl_put16(r+SL_HDR+8, (uint16_t)(int16_t)sim_dx); sl_put16(r+SL_HDR+10, (uint16_t)sim_caps); len = 12; }
  sl_seal(r, SL_T_INPUT, 0, 1, 0, len);
  return SL_FRAME;
}

static uint8_t pix[VF_W*VF_H]; static uint16_t pal[256];
static int check(void) { for (int i = 0; i < VF_W*VF_H; i++) if (disp[i] != pal[pix[i]]) return i + 1; return 0; }
static void scene_step(int f) {
  // gerak: beberapa persegi acak berubah; sebagian frame tak berubah sama sekali; status bar (baris 168+) jarang berubah
  int k = rand() % 4; if (rand()%5==0) k = 0;
  while (k--) { int x = rand()%300, y = rand()%160, w = 5+rand()%40, hh = 5+rand()%30; uint8_t c = rand()%256;
    for (int j = y; j < y+hh && j < 200; j++) for (int i = x; i < x+w && i < 320; i++) pix[j*VF_W+i] = c; }
  if (f % 50 == 0) for (int j = 168; j < 200; j++) for (int i = 0; i < 320; i++) pix[j*VF_W+i] = (uint8_t)(f/50 + i);
}
int main(void) {
  sl_crc_init();
  int fd = open("/tmp/vtx_sim_hs1", O_RDWR|O_CREAT|O_TRUNC, 0600); write(fd, "1", 1); hs_fd = fd; vtx_fd = 3;
  srand(12345);
  for (int c = 0; c < 256; c++) pal[c] = (uint16_t)(c * 257);
  for (int i = 0; i < VF_W*VF_H; i++) pix[i] = (uint8_t)((i / VF_W) + (i % VF_W));

  // ===== Tes 1: tanpa gangguan, paket jarang, ada kilatan palet =====
  int bad = 0, pal_hold = 0; unsigned frames = 0;
  uint16_t pal_prev[256]; memcpy(pal_prev, pal, sizeof pal);
  int unstable_left = 0;
  for (int f = 1; f <= 3000; f++) {
    scene_step(f);
    int flash = (f % 211 >= 100 && f % 211 < 106);                 // 6 frame kilatan, palet berubah tiap frame
    for (int c = 0; c < 256; c++) pal[c] = (uint16_t)(c * 257) ^ (flash ? (uint16_t)((f%211)*0x0841) : 0);
    if (vtx_send(pix, pal) != 0) { printf("send gagal tak terduga f=%d\n", f); return 1; }
    frames++;
    int stable = memcmp(pal, pal_prev, sizeof pal) == 0 && memcmp(pal, pal, sizeof pal) == 0;
    // palet frame ini = palet frame lalu dan frame lalu = frame sebelumnya (aman): tampilan HARUS sama persis
    static int stable_run; stable_run = stable ? stable_run + 1 : 0;
    if (stable_run >= 2) { int m = check(); if (m) { bad++; if (bad < 5) printf("TES1 beda piksel #%d di frame %d\n", m-1, f); } }
    memcpy(pal_prev, pal, sizeof pal);
  }
  printf("TES1 (sparse, kilatan palet, tanpa gangguan): frame=%u paket/frame=%.2f beda=%d\n", frames, (double)vtx_pkts/vtx_frames, bad);
  int t1 = bad;

  // ===== Tes 2: SPI error acak 5% -> harus pulih dalam <=3 frame sukses stabil =====
  bad = 0; sim_fail_pct = 5; unsigned okf = 0, ff = 0; int sinceFail = 99;
  for (int c = 0; c < 256; c++) pal[c] = (uint16_t)(c * 257);
  for (int f = 1; f <= 3000; f++) {
    scene_step(f);
    if (vtx_send(pix, pal) != 0) { ff++; sinceFail = 0; continue; }
    okf++; sinceFail++;
    if (sinceFail >= 4) { int m = check(); if (m) { bad++; if (bad < 5) printf("TES2 beda piksel #%d di frame %d\n", m-1, f); } }
  }
  printf("TES2 (SPI error 5%%): ok=%u gagal=%u beda=%d\n", okf, ff, bad);
  int t2 = bad;

  // ===== Tes 3: paket hilang diam-diam di S3 (CRC) 3% -> pulih dalam %d frame lewat refresh penuh =====
  bad = 0; sim_fail_pct = 0; sim_silent_pct = 3; int lastLoss = 0;
  memset(disp, 0, sizeof disp);
  // paksa refresh penuh dengan frame pertama baru: reset keadaan dengan palet berubah
  for (int c = 0; c < 256; c++) pal[c] = (uint16_t)(c * 263);
  int worstGap = 0, curGap = 0;
  for (int f = 1; f <= 6000; f++) {
    scene_step(f);
    vtx_send(pix, pal);
    if (check()) { curGap++; if (curGap > worstGap) worstGap = curGap; } else curGap = 0;
    (void)lastLoss;
  }
  printf("TES3 (paket hilang diam2 3%%): rentang tampilan salah terpanjang = %d frame (batas refresh %d)\n", worstGap, VTX_REFRESH_FRAMES);
  int t3 = worstGap > VTX_REFRESH_FRAMES + 3;

  // ===== Tes 4: S3 lama (INPUT len 8) -> selalu frame penuh =====
  sim_silent_pct = 0; sim_caps = -1; vtx_caps = 0; unsigned p0 = vtx_pkts, f0 = vtx_frames;
  for (int f = 1; f <= 200; f++) { scene_step(f); vtx_send(pix, pal); }
  double ppf = (double)(vtx_pkts-p0)/(vtx_frames-f0);
  printf("TES4 (S3 lama tanpa caps): paket/frame=%.2f (harus 17.00) caps=%u\n", ppf, vtx_caps);
  int t4 = !(ppf > 16.99 && ppf < 17.01);

  // ===== Tes 5: dx mouse dijumlah benar =====
  sim_caps = 3; sim_dx = 5; vtx_mouse_acc = 0; vtx_use_sparse = 1; p0 = vtx_pkts;
  vtx_send(pix, pal); unsigned n = vtx_pkts - p0;
  printf("TES5 (mouse): %u paket x dx=5 -> acc=%d (harus %u)\n", n, (int)vtx_mouse_acc, n*5);
  int t5 = ((unsigned)vtx_mouse_acc != n*5);

  // ===== Tes 6 (LFX_PROF_V1): baris profil terisi, lalu kosong kalau tak ada paket baru =====
  char pl[300]; vtx_hz = 40000000;
  int r1 = vtx_prof_line(pl, sizeof pl), r2 = vtx_prof_line(pl + 0, sizeof pl);
  int t6 = !(r1 == 1 && r2 == 0 && strstr(pl, "prof/paket") && strstr(pl, "kabel 819"));
  printf("TES6 (profil): baris=%d kedua=%d -> %s\n", r1, r2, t6 ? "SALAH" : "ok");

  printf("%s\n", (t1||t2||t3||t4||t5||t6) ? "GAGAL" : "SEMUA LOLOS");
  return (t1||t2||t3||t4||t5||t6);
}
