// s3_doom.ino -- Accretion v3: layar + tombol untuk DOOM yang berjalan di Luckfox (320x200).
// Sketsa mandiri (menggantikan firmware HP sementara). Butuh library LovyanGFX.
// Core 1 (loop): terima SPI. Core 0: kirim ke layar lewat DMA.
#include <Arduino.h>
#include <Wire.h>
#define LGFX_USE_V1
#include <LovyanGFX.hpp>
#include "driver/spi_slave.h"
#include "driver/gpio.h"
#include "esp_heap_caps.h"
#include "vframe.h"

#define ROT       1          // gambar terbalik -> ganti 3
#define LCD_HZ    40000000   // kabel bagus: coba 60000000
#define PIN_CLK   39
#define PIN_MOSI  38
#define PIN_MISO  40
#define PIN_CS    9
#define PIN_HS    8
#define GX        80         // (480-320)/2
#define GY        60         // (320-200)/2
#define CHUNK     20         // baris per kiriman DMA

class LGFX : public lgfx::LGFX_Device {
  lgfx::Panel_ST7796 panel; lgfx::Bus_SPI bus; lgfx::Light_PWM light;
public:
  LGFX() {
    { auto c = bus.config(); c.spi_host = SPI2_HOST; c.spi_mode = 0; c.freq_write = LCD_HZ; c.freq_read = 16000000;
      c.dma_channel = SPI_DMA_CH_AUTO; c.pin_sclk = 12; c.pin_mosi = 11; c.pin_miso = 13; c.pin_dc = 2;
      bus.config(c); panel.setBus(&bus); }
    { auto c = panel.config(); c.pin_cs = 10; c.pin_rst = 14; c.pin_busy = -1;
      c.memory_width = c.panel_width = 320; c.memory_height = c.panel_height = 480;
      c.invert = true; c.rgb_order = false; c.bus_shared = false; panel.config(c); }
    { auto c = light.config(); c.pin_bl = 21; c.freq = 44100; c.pwm_channel = 7; light.config(c); panel.setLight(&light); }
    setPanel(&panel);
  }
};

static LGFX lcd;
static uint8_t  *fb[2], *txb, *rxb;
static uint16_t *dmab[2], pal[2][256];
static QueueHandle_t qReady, qFree;
static volatile uint16_t shownFps = 0, buttons = 0;
static volatile uint32_t dropped = 0;

static void IRAM_ATTR onSetup(spi_slave_transaction_t*) { gpio_set_level((gpio_num_t)PIN_HS, 1); }
static void IRAM_ATTR onDone (spi_slave_transaction_t*) { gpio_set_level((gpio_num_t)PIN_HS, 0); }

static void drawStatus() {
  lcd.setTextColor(TFT_WHITE, TFT_BLACK); lcd.setCursor(GX, 290);
  lcd.printf("layar %u fps   drop %lu   ", shownFps, (unsigned long)dropped);
}

// FT6236 -> bitmask. Kiri (x<80): panah. Kanan (x>=400): atas = USE, bawah = FIRE.
static uint16_t readTouch() {
  Wire.beginTransmission(0x38); Wire.write(0x02);
  if (Wire.endTransmission(false) != 0 || Wire.requestFrom(0x38, 11) != 11) return 0;
  uint8_t b[11]; for (int i = 0; i < 11; i++) b[i] = Wire.read();
  uint16_t m = 0;
  int n = b[0] & 0x0F; if (n > 2) n = 0;
  for (int i = 0; i < n; i++) {
    const uint8_t* p = b + 1 + i * 6;
    int rx = ((p[0] & 0x0F) << 8) | p[1], ry = ((p[2] & 0x0F) << 8) | p[3];
    int x = (ROT == 1) ? ry : 479 - ry, y = (ROT == 1) ? 319 - rx : rx;
    if (x < 80 && y < 80) m |= BTN_MENU;
    else if (x >= 400) m |= (y < 160) ? BTN_USE : BTN_FIRE;
    else if (x < 80) {                       // D-pad berpusat di (40,230)
      int ax = x - 40, ay = y - 230;
      if (abs(ax) > abs(ay)) m |= ax < 0 ? BTN_LEFT : BTN_RIGHT;
      else m |= ay < 0 ? BTN_UP : BTN_DOWN;
    }
  }
  return m;
}

static void displayTask(void*) {
  uint32_t frames = 0, t0 = millis(), tt = 0;
  for (;;) {
    int k;
    if (xQueueReceive(qReady, &k, pdMS_TO_TICKS(10)) == pdTRUE) {
      lcd.startWrite();
      for (int y = 0, c = 0; y < VF_H; y += CHUNK, c ^= 1) {
        lcd.waitDMA();
        const uint8_t* s = fb[k] + y * VF_W;
        for (int i = 0; i < VF_W * CHUNK; i++) dmab[c][i] = __builtin_bswap16(pal[k][s[i]]);
        lcd.pushImageDMA(GX, GY + y, VF_W, CHUNK, (lgfx::swap565_t*)dmab[c]);
      }
      lcd.waitDMA(); lcd.endWrite();
      xQueueSend(qFree, &k, 0);
      frames++;
      vTaskDelay(1);                         // beri napas idle task core 0 (watchdog)
    }
    uint32_t now = millis();
    if (now - tt >= 15) { tt = now; buttons = readTouch(); }
    if (now - t0 >= 1000) { shownFps = frames * 1000 / (now - t0); frames = 0; t0 = now; drawStatus(); }
  }
}

void setup() {
  Serial.begin(115200);
  lcd.init(); lcd.setRotation(ROT); lcd.fillScreen(TFT_BLACK); lcd.setBrightness(200); lcd.setTextSize(2);
  Wire.begin(6, 7); Wire.setClock(400000);
  lcd.drawString("menunggu Luckfox...", GX + 40, GY + 90);
  lcd.drawString("^", 34, 190); lcd.drawString("v", 34, 260); lcd.drawString("<", 6, 224); lcd.drawString(">", 62, 224);
  lcd.drawString("MENU", 16, 30); lcd.drawString("USE", 422, 80); lcd.drawString("FIRE", 416, 230);

  for (int i = 0; i < 2; i++) {
    fb[i]   = (uint8_t*)heap_caps_calloc(1, VF_W * VF_H, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (!fb[i]) fb[i] = (uint8_t*)heap_caps_calloc(1, VF_W * VF_H, MALLOC_CAP_SPIRAM);
    dmab[i] = (uint16_t*)heap_caps_malloc(VF_W * CHUNK * 2, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
  }
  txb = (uint8_t*)heap_caps_calloc(1, SL_FRAME, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
  rxb = (uint8_t*)heap_caps_calloc(1, SL_FRAME, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
  if (!fb[0] || !fb[1] || !dmab[0] || !dmab[1] || !txb || !rxb) { Serial.println("alokasi gagal"); while (1) delay(1000); }

  qReady = xQueueCreate(2, sizeof(int)); qFree = xQueueCreate(2, sizeof(int));
  int k = 1; xQueueSend(qFree, &k, 0);       // buffer 0 dipegang penerima

  sl_crc_init();
  pinMode(PIN_HS, OUTPUT); digitalWrite(PIN_HS, LOW);
  spi_bus_config_t bc = {};
  bc.mosi_io_num = PIN_MOSI; bc.miso_io_num = PIN_MISO; bc.sclk_io_num = PIN_CLK;
  bc.quadwp_io_num = -1; bc.quadhd_io_num = -1; bc.max_transfer_sz = SL_FRAME;
  spi_slave_interface_config_t sc = {};
  sc.spics_io_num = PIN_CS; sc.queue_size = 1; sc.mode = 0; sc.post_setup_cb = onSetup; sc.post_trans_cb = onDone;
  gpio_set_pull_mode((gpio_num_t)PIN_CLK, GPIO_PULLDOWN_ONLY);
  gpio_set_pull_mode((gpio_num_t)PIN_MOSI, GPIO_PULLUP_ONLY);
  gpio_set_pull_mode((gpio_num_t)PIN_CS, GPIO_PULLUP_ONLY);
  if (spi_slave_initialize(SPI3_HOST, &bc, &sc, SPI_DMA_CH_AUTO) != ESP_OK) { Serial.println("SPI slave gagal"); while (1) delay(1000); }

  xTaskCreatePinnedToCore(displayTask, "lcd", 4096, nullptr, 3, nullptr, 0);
}

void loop() {
  static int cur = 0;
  static vf_rx_t st = {};
  static uint16_t seq = 0;

  sl_put16(txb + SL_HDR, buttons); sl_put16(txb + SL_HDR + 2, shownFps); sl_put32(txb + SL_HDR + 4, dropped);
  sl_seal(txb, SL_T_INPUT, 0, ++seq, 0, 8);

  spi_slave_transaction_t t = {};
  t.length = SL_FRAME * 8; t.tx_buffer = txb; t.rx_buffer = rxb;
  if (spi_slave_transmit(SPI3_HOST, &t, portMAX_DELAY) != ESP_OK || t.trans_len < SL_FRAME * 8) return;

  sl_hdr_t h;
  if (sl_open(rxb, &h) != SL_OK || h.type != SL_T_VIDEO) return;
  if (!vf_unpack(&st, rxb + SL_HDR, h.len, fb[cur], pal[cur])) return;

  int nxt;
  if (xQueueReceive(qFree, &nxt, 0) == pdTRUE) { xQueueSend(qReady, &cur, 0); cur = nxt; }
  else dropped++;                            // layar masih sibuk: frame ini ditimpa berikutnya
}
