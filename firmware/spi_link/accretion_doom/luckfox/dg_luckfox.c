// dg_luckfox.c -- platform doomgeneric: gambar dikirim ke ESP32-S3 lewat SPI, tombol diterima balik.
//   ./doom -iwad doom1.wad [-hs 54] [-spihz 40000000] [-spidev /dev/spidev0.0]
#define _GNU_SOURCE
#include <string.h>
#include "vtx.h"
#include "doomkeys.h"
#include "doomgeneric.h"

extern uint16_t DG_PalWire[256];           // RGB565 byte-swap (dari i_video.c)
extern const unsigned char* DG_FrameSrc;   // frame 320x200 indeks palet

static const char* opt_dev = "/dev/spidev0.0";
static uint32_t opt_hz = 40000000;
static int opt_gpio = 54;

void DG_Init(void) {
  if (vtx_open(opt_dev, opt_hz, opt_gpio) < 0) { fprintf(stderr, "link SPI gagal dibuka\n"); exit(1); }
}

void DG_DrawFrame(void) {
  static uint16_t pal[256];
  static double tp; static unsigned sent, fail;
  if (!DG_FrameSrc) return;
  for (int i = 0; i < 256; i++) pal[i] = (uint16_t)((DG_PalWire[i] >> 8) | (DG_PalWire[i] << 8));
  if (vtx_send(DG_FrameSrc, pal) == 0) sent++; else fail++;
  double t = now_s();
  if (t - tp >= 2.0) {
    printf("kirim=%.1f fps  S3 tampil=%u fps  drop=%u  gagal=%u\n", sent / (t - tp), vtx_s3_fps, vtx_s3_drop, fail);
    fflush(stdout); sent = 0; tp = t;
  }
}

uint32_t DG_GetTicksMs(void) { return (uint32_t)(uint64_t)(now_s() * 1000.0); }
void DG_SleepMs(uint32_t ms) { usleep(ms * 1000); }
void DG_SetWindowTitle(const char* t) { (void)t; }

int DG_GetKey(int* pressed, unsigned char* key) {
  // Satu tombol bisa jadi dua tombol DOOM (FIRE juga ENTER supaya bisa memilih di menu).
  static const struct { uint16_t btn; unsigned char k; } map[] = {
    { BTN_UP, KEY_UPARROW }, { BTN_DOWN, KEY_DOWNARROW }, { BTN_LEFT, KEY_LEFTARROW }, { BTN_RIGHT, KEY_RIGHTARROW },
    { BTN_FIRE, KEY_FIRE }, { BTN_FIRE, KEY_ENTER }, { BTN_USE, KEY_USE }, { BTN_MENU, KEY_ESCAPE } };
  static unsigned down;                    // bit ke-i = map[i] sedang ditekan
  for (unsigned i = 0; i < sizeof map / sizeof map[0]; i++) {
    int now = (vtx_buttons & map[i].btn) != 0, was = (down >> i) & 1;
    if (now != was) { down ^= 1u << i; *pressed = now; *key = map[i].k; return 1; }
  }
  return 0;
}

int main(int argc, char** argv) {
  for (int i = 1; i + 1 < argc; i++) {
    if (!strcmp(argv[i], "-hs")) opt_gpio = atoi(argv[i + 1]);
    else if (!strcmp(argv[i], "-spihz")) opt_hz = (uint32_t)strtoul(argv[i + 1], NULL, 0);
    else if (!strcmp(argv[i], "-spidev")) opt_dev = argv[i + 1];
  }
  doomgeneric_Create(argc, argv);
  for (;;) doomgeneric_Tick();
}
