// LFX_TERM_V1 -- Terminal Luckfox (Accretion v3): katalog perintah, output bisa digulir.
// Ketik bebas terkunci sampai "Mode bebas" diaktifkan (peringatan + hitung mundur 5 dtk).
#if RP_LFX_LINK
struct TermCmd { const char* label; const char* cmd; uint8_t ask; };   // cmd null = judul; label null = ketik bebas
static const TermCmd TERM_CAT[] = {
  {"PENYIMPANAN",nullptr,0},
  {"Sisa ruang","df -h",0}, {"Isi /userdata","ls -la /userdata",0}, {"Folder data","ls -la /userdata/accretion",0},
  {"Ukuran file","du -sh /userdata/* 2>/dev/null",0}, {"Isi /oem","ls -la /oem",0},
  {"SISTEM",nullptr,0},
  {"RAM","free",0}, {"Uptime & beban","uptime",0}, {"Proses","ps",0}, {"Top (sekali)","top -b -n 1 | head -n 20",0},
  {"Versi Linux","uname -a",0}, {"Suhu (mili C)","cat /sys/class/thermal/thermal_zone0/temp",0},
  {"LINK & LOG",nullptr,0},
  {"Log splfsd","tail -n 40 /tmp/splfsd.log",0}, {"Log kernel","dmesg | tail -n 40",0},
  {"Perangkat SPI","ls -l /dev/spidev*",0}, {"Opsi splfsd","cat /userdata/splfsd.conf",0}, {"Jaringan","ifconfig -a",0},
  {"AKSI",nullptr,0},
  {"Simpan cache (sync)","sync && echo OK",0}, {"Matikan DOOM","killall doom && echo OK",1}, {"Reboot Luckfox","sleep 1; reboot",1},
  {"BEBAS",nullptr,0}, {nullptr,"",0},
};
#define TERM_N ((int)(sizeof(TERM_CAT)/sizeof(TERM_CAT[0])))
#define TERM_CAP 33000
#define TERM_TOP (STATUS_H + 32)
#define TERM_ROW 30
enum { TV_LIST, TV_OUT, TV_SET, TV_WARN, TV_ASK, TV_TYPE };
static int  termView = TV_LIST, termAsk = -1, termScroll = 0, termMax = 0, termX0 = 0, termY0 = 0, termLy = 0, termState = 0, termLeft = 0;
static bool termFree = false, termRun = false, termMoved = false, termDown = false;   // termFree tidak disimpan: mati lagi setelah restart
static char* termBuf = nullptr;
static size_t termLen = 0;
static uint32_t termLastMs = 0, termWarnMs = 0, termCode = 0;
static String termInput, termCmd;

static void termStartCmd(const String& c) {
  termCmd = c; termView = TV_OUT; termLen = 0; termScroll = 0; kbVisible = false; kbTarget = nullptr;
  termState = lfxSD.termStart(c.c_str()); termRun = termState == FS_OK; needRedraw = true;
}
void termPoll() {
  if (termView == TV_WARN) {                                   // hitung mundur
    int left = 5 - (int)((millis() - termWarnMs) / 1000); if (left < 0) left = 0;
    if (left != termLeft) { termLeft = left; needRedraw = true; }
    return;
  }
  if (!termRun || millis() - termLastMs < 250 || !termBuf) return;
  termLastMs = millis();
  uint16_t n = 0; uint32_t running = 0, code = 0;
  int st = lfxSD.termRead(termLen, (uint8_t*)termBuf + termLen, TERM_CAP - termLen, &n, &running, &code);
  if (st != FS_OK) { if (st != FS_ELINK) { termState = st; termRun = false; needRedraw = true; } return; }
  termLen += n; termCode = code;
  if ((!running && !n) || termLen >= TERM_CAP) termRun = false;
  if (n || !termRun) needRedraw = true;
}
void termEnter() {
  if (!termBuf) termBuf = (char*)ps_malloc(TERM_CAP);
  termView = TV_LIST; termScroll = 0; termDown = false;
}
void termExit() {
  if (termRun) lfxSD.termStop();
  termRun = false; kbVisible = false; kbTarget = nullptr;
}

static void termBtn(LGFX_Sprite& s, int x, int y, int w, const char* t, uint16_t bg) {
  nyxAaRR(s, x, y, w, 30, 10, bg);
  s.setTextColor(0xFFFF); s.setCursor(x + (w - (int)s.textWidth(t)) / 2, y + 11); s.print(t);
}
static int termBtnY() { return backY() - 36; }

void drawTerm(LGFX_Sprite& s) {
  s.unloadFont(); s.setFont(&lgfx::fonts::Font0); s.setTextSize(1); s.fillScreen(0x0000);
  const uint16_t green = 0x47E9, gray = 0x2124, blue = 0x2B5F, red = 0xD104, dim = 0x8410;
  const int W = SCR_W, half = (W - 24) / 2;
  if (termView == TV_LIST) {
    int y = TERM_TOP - termScroll;
    for (int i = 0; i < TERM_N; i++, y += TERM_ROW) {
      if (y + TERM_ROW < TERM_TOP || y > backY()) continue;
      const TermCmd& c = TERM_CAT[i];
      if (c.label && !c.cmd) { s.setTextColor(dim); s.setCursor(10, y + 14); s.print(c.label); continue; }
      nyxAaRR(s, 6, y + 2, W - 12, TERM_ROW - 4, 8, gray);
      const char* l = c.label ? c.label : (termFree ? "Ketik perintah sendiri" : "Ketik perintah (terkunci)");
      s.setTextColor(c.ask ? red : (!c.label && !termFree) ? dim : 0xFFFF); s.setCursor(16, y + 11); s.print(l);
      if (c.label && W >= 320) { s.setTextColor(dim); int n = (W - 180) / 6; s.setCursor(160, y + 11); s.printf("%.*s", n, c.cmd); }
    }
    termMax = max(0, TERM_N * TERM_ROW - (backY() - TERM_TOP));
  } else if (termView == TV_OUT) {
    const int cols = min((W - 12) / 6, 90), bot = termBtnY() - 4;
    int y = TERM_TOP + 16 - termScroll, col = 0, lines = 0; char line[92];
    for (size_t i = 0; termBuf && i <= termLen; i++) {          // bungkus baris
      char ch = i < termLen ? termBuf[i] : '\n';
      if (ch == '\n' || col >= cols) {
        line[col] = 0;
        if (y >= TERM_TOP + 16 && y + 8 <= bot) { s.setTextColor(green); s.setCursor(6, y); s.print(line); }
        y += 11; lines++; col = 0;
        if (ch == '\n') continue;
      }
      if (ch == '\t') ch = ' ';
      if (ch >= 32 && ch < 127) line[col++] = ch;
    }
    termMax = max(0, lines * 11 - (bot - TERM_TOP - 16));
    s.setTextColor(0xFFFF); s.setCursor(6, TERM_TOP + 2); s.printf("$ %.*s", cols - 2, termCmd.c_str());
    char st[60];
    if (termState == FS_EBADPATH || termState == FS_EBADOP) strcpy(st, "splfsd lama: update Luckfox dulu");
    else if (termState == FS_ELINK) strcpy(st, "Luckfox tidak menjawab");
    else if (termState != FS_OK) strcpy(st, "Gagal: masih ada perintah jalan?");
    else if (termRun) strcpy(st, "Jalan...");
    else snprintf(st, sizeof st, "Selesai (kode %u)%s", (unsigned)termCode, termCode == 124 ? " dihentikan" : "");
    s.setTextColor(dim); s.setCursor(6, bot - 8 + 8); s.print(st);
    termBtn(s, 8, termBtnY(), half, "Tutup", gray);
    termBtn(s, 16 + half, termBtnY(), half, termRun ? "Stop" : "Ulangi", termRun ? red : blue);
  } else if (termView == TV_SET) {
    nyxAaRR(s, 6, TERM_TOP + 8, W - 12, 40, 10, gray);
    s.setTextColor(0xFFFF); s.setCursor(16, TERM_TOP + 24); s.print("Mode bebas");
    termBtn(s, W - 76, TERM_TOP + 13, 60, termFree ? "ON" : "OFF", termFree ? red : dim);
  } else if (termView == TV_WARN || termView == TV_ASK) {
    const bool w = termView == TV_WARN;
    const char* a[] = { w ? "PERINGATAN" : "Yakin?", w ? "Perintah bebas jalan sebagai root." : TERM_CAT[termAsk].label,
                        w ? "Salah ketik bisa hapus file atau" : "", w ? "bikin Luckfox gagal boot." : "" };
    for (int i = 0; i < 4; i++) { s.setTextColor(i ? 0xFFFF : red); s.setCursor(12, TERM_TOP + 20 + i * 16); s.print(a[i]); }
    char t[24];
    if (w && termLeft > 0) snprintf(t, sizeof t, "Tunggu %d", termLeft); else strcpy(t, w ? "Aktifkan" : "Jalankan");
    termBtn(s, 8, termBtnY(), half, "Batal", gray);
    termBtn(s, 16 + half, termBtnY(), half, t, (w && termLeft > 0) ? dim : red);
  } else {
    s.setTextColor(green); s.setCursor(8, TERM_TOP + 8); s.printf("$ %s_", termInput.c_str());
    termBtn(s, W - 110, kbY() - 36, 102, "Jalankan", blue);
  }
  s.fillRect(0, 0, W, TERM_TOP, 0x0000);
  drawStatusBar(s);
  s.setTextColor(0xFFFF); s.setCursor(10, STATUS_H + 12); s.print("Terminal Luckfox");
  if (termView == TV_LIST) { s.setTextColor(termFree ? red : dim); s.setCursor(W - 70, STATUS_H + 12); s.print("[Atur]"); }
  if (kbVisible) drawKb(s); else drawBack(s);
  drawToast(s);
}

static void termTap(int x, int y) {
  const bool right = x >= SCR_W / 2, onBtn = y >= termBtnY() && y < termBtnY() + 32;
  needRedraw = true;
  if (termView == TV_LIST) {
    if (y < TERM_TOP) { if (x > SCR_W - 90 && y > STATUS_H) termView = TV_SET; return; }
    int i = (y - TERM_TOP + termScroll) / TERM_ROW;
    if (i < 0 || i >= TERM_N || !TERM_CAT[i].cmd) return;
    if (!TERM_CAT[i].label) {
      if (!termFree) { termView = TV_SET; return; }
      termView = TV_TYPE; kbTarget = &termInput; kbVisible = true; kbMode = KB_LOWER;
    } else if (TERM_CAT[i].ask) { termAsk = i; termView = TV_ASK; }
    else termStartCmd(TERM_CAT[i].cmd);
  } else if (termView == TV_OUT) {
    if (!onBtn) return;
    if (!right) { if (termRun) lfxSD.termStop(); termRun = false; termView = TV_LIST; termScroll = 0; }
    else if (termRun) lfxSD.termStop();
    else termStartCmd(String(termCmd));
  } else if (termView == TV_SET) {
    if (y >= TERM_TOP + 8 && y < TERM_TOP + 48) {
      if (termFree) termFree = false; else { termView = TV_WARN; termWarnMs = millis(); termLeft = 5; }
    }
  } else if (termView == TV_WARN || termView == TV_ASK) {
    if (!onBtn) return;
    if (!right) termView = TV_LIST;
    else if (termView == TV_ASK) termStartCmd(TERM_CAT[termAsk].cmd);
    else if (termLeft == 0) { termFree = true; termView = TV_LIST; }
  }
}

void termTouch(int x, int y, bool held, bool isNew) {
  if (kbVisible) {
    if (!isNew) return;
    if (y >= kbY() - 2) kbTouch(x, y);
    else if (y >= kbY() - 36 && x >= SCR_W - 110) { if (termInput.length() && termInput.length() < 200 && termFree) termStartCmd(termInput); }
    else if (y < kbY() - 40) { kbVisible = false; kbTarget = nullptr; termView = TV_LIST; }
    needRedraw = true; return;
  }
  if (isNew) {
    if (isBack(x, y)) { if (termView == TV_LIST) navBack(); else { if (termRun) lfxSD.termStop(); termRun = false; termView = TV_LIST; termScroll = 0; needRedraw = true; } return; }
    termDown = true; termMoved = false; termX0 = x; termY0 = termLy = y; return;
  }
  if (!termDown) return;
  if (held) {
    if (abs(y - termY0) > 8) termMoved = true;
    if (termMoved) { termScroll = constrain(termScroll - (y - termLy), 0, termMax); needRedraw = true; }
    termLy = y; return;
  }
  termDown = false;
  if (!termMoved) termTap(termX0, termY0);
}
#endif
