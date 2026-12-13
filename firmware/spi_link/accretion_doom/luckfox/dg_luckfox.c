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
  double t = now_s();
  static double t_ok; static int ever_ok;
  if (!t_ok) t_ok = t;
  if (vtx_send(DG_FrameSrc, pal) == 0) { sent++; t_ok = t; ever_ok = 1; } else fail++;
  // DOOM_PLAY_V1: layar ESP32 hilang (HP keluar dari app / mati) -> berhenti sendiri supaya daemon file bisa kembali.
  if (t - t_ok > (ever_ok ? 4.0 : 25.0)) { fprintf(stderr, "link ke S3 putus, doom berhenti\n"); exit(0); }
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
    { BTN_FIRE, KEY_FIRE }, { BTN_FIRE, KEY_ENTER }, { BTN_USE, KEY_USE }, { BTN_MENU, KEY_ESCAPE },
    { BTN_OK, KEY_ENTER }, { BTN_SLEFT, KEY_STRAFE_L }, { BTN_SRIGHT, KEY_STRAFE_R }, { BTN_RUN, KEY_RSHIFT }, { BTN_MAP, KEY_TAB } };
  static unsigned down;                    // bit ke-i = map[i] sedang ditekan
  if (vtx_buttons & BTN_QUIT) { printf("S3 minta keluar\n"); fflush(stdout); exit(0); }   // DOOM_PLAY_V1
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
