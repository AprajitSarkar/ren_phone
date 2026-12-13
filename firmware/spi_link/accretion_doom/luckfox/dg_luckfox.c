// dg_luckfox.c -- platform doomgeneric: gambar dikirim ke ESP32-S3 lewat SPI, tombol diterima balik.
//   ./doom -iwad doom1.wad [-hs 54] [-spihz 40000000] [-spidev /dev/spidev0.0] [-mouse 8] [-nosparse]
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
static int opt_mouse = 8;   // pengali geser-lihat: piksel jari x N (g_game.c: angleturn -= mousex*8; 8192 = 1 putaran penuh)

#include <pthread.h>
static pthread_t tx_thr;
static pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t cv = PTHREAD_COND_INITIALIZER;
static uint8_t  slot_pix[2][VF_W * VF_H];
static uint16_t slot_pal[2][256];
static int ready = -1, sending = -1;                 // indeks slot, -1 = tidak ada
static volatile unsigned sent, fail;
static volatile double t_ok; static volatile int ever_ok;

static void* tx_thread(void* a) {
  (void)a;
  for (;;) {
    pthread_mutex_lock(&mu);
    while (ready < 0) pthread_cond_wait(&cv, &mu);
    sending = ready; ready = -1;
    int s = sending;
    pthread_mutex_unlock(&mu);

    if (vtx_send(slot_pix[s], slot_pal[s]) == 0) { sent++; t_ok = now_s(); ever_ok = 1; } else fail++;

    pthread_mutex_lock(&mu);
    sending = -1;
    pthread_mutex_unlock(&mu);
  }
  return NULL;
}

void DG_Init(void) {
  if (vtx_open(opt_dev, opt_hz, opt_gpio) < 0) { fprintf(stderr, "link SPI gagal dibuka\n"); exit(1); }
  pthread_create(&tx_thr, NULL, tx_thread, NULL);
}

// Doom hanya menyalin frame ke slot kosong, lalu lanjut render. Pengiriman SPI jalan di thread sendiri,
// jadi waktu per frame = max(render, kirim), bukan jumlahnya. Kalau pengirim masih sibuk, frame lama ditimpa.
void DG_DrawFrame(void) {
  static double tp; static unsigned sent0, pk0, fr0;
  if (!DG_FrameSrc) return;
  double t = now_s();

  pthread_mutex_lock(&mu);
  int w = (sending == 0) ? 1 : 0;      // slot yang tidak sedang dikirim
  ready = -1;                          // klaim slot w (frame pending lama dibuang)
  pthread_mutex_unlock(&mu);

  memcpy(slot_pix[w], DG_FrameSrc, VF_W * VF_H);
  for (int i = 0; i < 256; i++) slot_pal[w][i] = (uint16_t)((DG_PalWire[i] >> 8) | (DG_PalWire[i] << 8));

  pthread_mutex_lock(&mu);
  ready = w;
  pthread_cond_signal(&cv);
  pthread_mutex_unlock(&mu);

  // DOOM_PLAY_V1: layar ESP32 hilang -> berhenti sendiri supaya daemon file bisa kembali.
  if (!t_ok) t_ok = t;
  if (t - t_ok > (ever_ok ? 4.0 : 25.0)) { fprintf(stderr, "link ke S3 putus, doom berhenti\n"); exit(0); }
  if (t - tp >= 2.0) {
    unsigned s = sent, pk = vtx_pkts, fr = vtx_frames;
    printf("kirim=%.1f fps  S3 tampil=%u fps  drop=%u  gagal=%u  paket/frame=%.1f%s%s\n", (s - sent0) / (t - tp), vtx_s3_fps, vtx_s3_drop, fail,
           fr != fr0 ? (double)(pk - pk0) / (fr - fr0) : 0.0, (vtx_caps & VTX_CAP_SPARSE) && vtx_use_sparse ? " [jarang]" : "", (vtx_caps & VTX_CAP_MOUSE) ? " [mouse]" : "");
    fflush(stdout); sent0 = s; pk0 = pk; fr0 = fr; tp = t;
  }
}

// Geser-lihat dari layar HP (hook di i_input.c). Dipanggil dari thread utama; angka diisi thread pengirim.
int DG_MouseTake(void) {
  int dx = __atomic_exchange_n(&vtx_mouse_acc, 0, __ATOMIC_RELAXED);
  if (dx > 4000) dx = 4000; else if (dx < -4000) dx = -4000;     // jaga2: satu lonjakan tidak boleh memutar berkali-kali
  return dx * opt_mouse;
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
    else if (!strcmp(argv[i], "-mouse")) opt_mouse = atoi(argv[i + 1]);
  }
  for (int i = 1; i < argc; i++) if (!strcmp(argv[i], "-nosparse")) vtx_use_sparse = 0;
  doomgeneric_Create(argc, argv);
  for (;;) doomgeneric_Tick();
}
