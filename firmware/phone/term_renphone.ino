// LFX_TERM_V2 -- Terminal Luckfox (Accretion v3): tampilan terminal + katalog chip.
// Ketik bebas terkunci sampai "Mode bebas" aktif (peringatan + hitung mundur 5 dtk).
#if RP_LFX_LINK
struct TermCmd { uint8_t cat; const char* label; const char* cmd; uint8_t ask; };
static const char* const TERM_CATN[] = { "Disk", "Sistem", "Log", "Aksi" };
static const TermCmd TERM_CAT[] = {
  {0,"df -h","df -h",0}, {0,"ls data","ls -la /userdata/accretion",0}, {0,"ls userdata","ls -la /userdata",0},
  {0,"ls oem","ls -la /oem",0}, {0,"du","du -sh /userdata/* 2>/dev/null",0},
  {1,"free","free",0}, {1,"uptime","uptime",0}, {1,"ps","ps",0}, {1,"top","top -b -n 1 | head -n 20",0},
  {1,"uname","uname -a",0}, {1,"suhu","cat /sys/class/thermal/thermal_zone0/temp",0},
  {2,"splfsd log","tail -n 40 /tmp/splfsd.log",0}, {2,"dmesg","dmesg | tail -n 40",0}, {2,"spidev","ls -l /dev/spidev*",0},
  {2,"conf","cat /userdata/splfsd.conf",0}, {2,"ifconfig","ifconfig -a",0},
  {3,"sync","sync && echo OK",0}, {3,"stop doom","killall doom && echo OK",1}, {3,"reboot","sleep 1; reboot",1},
};
#define TERM_N ((int)(sizeof(TERM_CAT)/sizeof(TERM_CAT[0])))
#define TERM_CAP 40000
#define TERM_TOP (STATUS_H + 26)
enum { TV_MAIN, TV_SET, TV_WARN, TV_TYPE };
enum { TB_CAT = 100, TB_SET = 200, TB_TYPE, TB_STOP, TB_CLEAR, TB_NO, TB_YES, TB_FREE, TB_RUN, TB_CLOSE };
static int  termView = TV_MAIN, termSel = 0, termAsk = -1, termScroll = 0, termMax = 0, termX0 = 0, termY0 = 0, termLy = 0, termLeft = 0;
static bool termFree = false, termRun = false, termMoved = false, termDown = false;   // termFree mati lagi setelah restart
static char* termBuf = nullptr;
static size_t termLen = 0;
static uint32_t termOff = 0, termLastMs = 0, termWarnMs = 0;
static String termInput;
static int termHx[24], termHy[24], termHw[24], termHid[24], termHn = 0;   // daerah sentuh, diisi saat menggambar

static const char* termUser() { const char* u = devRegName(); return (u && u[0]) ? u : "ren"; }
static void termAdd(const char* t, size_t n) {
  if (!termBuf || n >= TERM_CAP / 2) return;
  if (termLen + n >= TERM_CAP) {                              // buang separuh paling lama
    size_t cut = termLen / 2;
    memmove(termBuf, termBuf + cut, termLen - cut); termLen -= cut;
  }
  memcpy(termBuf + termLen, t, n); termLen += n; termScroll = 0; needRedraw = true;
}
static void termPrint(const char* t) { termAdd(t, strlen(t)); }
static void termPrompt(const char* c) { termPrint(termUser()); termPrint("@luckfox:~$ "); termPrint(c); termPrint("\n"); }

static void termExec(const char* c) {
  if (termRun) { showToast("Tunggu atau tekan Stop dulu"); return; }
  termPrompt(c);
  if (!strcmp(c, "clear")) { termLen = 0; return; }
  if (!strcmp(c, "help")) {
    for (int i = 0; i < TERM_N; i++) { termPrint("  "); termPrint(TERM_CAT[i].cmd); termPrint("\n"); }
    return;
  }
  int st = lfxSD.termStart(c);
  if (st == FS_OK) { termRun = true; termOff = 0; }
  else if (st == FS_EBADPATH || st == FS_EBADOP) termPrint("[splfsd lama: update Luckfox dulu]\n");
  else if (st == FS_ELINK) termPrint("[Luckfox tidak menjawab]\n");
  else termPrint("[gagal: masih ada perintah jalan?]\n");
}

void termPoll() {
  if (termView == TV_WARN) {
    int left = 5 - (int)((millis() - termWarnMs) / 1000); if (left < 0) left = 0;
    if (left != termLeft) { termLeft = left; needRedraw = true; }
    return;
  }
  if (!termRun || millis() - termLastMs < 250) return;
  termLastMs = millis();
  static uint8_t* chunk = nullptr;
  if (!chunk) chunk = (uint8_t*)ps_malloc(FS_CHUNK);
  if (!chunk) return;
  uint16_t n = 0; uint32_t running = 0, code = 0;
  int st = lfxSD.termRead(termOff, chunk, FS_CHUNK, &n, &running, &code);
  if (st != FS_OK) { if (st != FS_ELINK) { termRun = false; termPrint("[error link]\n"); } return; }
  if (n) { termAdd((const char*)chunk, n); termOff += n; }
  else if (!running) {
    termRun = false;
    char t[48]; snprintf(t, sizeof t, "\n[selesai: %u%s]\n", (unsigned)code, code == 124 ? " dihentikan" : "");
    termPrint(t);
  }
}
void termEnter() {
  if (!termBuf) termBuf = (char*)ps_malloc(TERM_CAP);
  termView = TV_MAIN; termScroll = 0; termDown = false; termAsk = -1;
  if (!termLen) termPrint("Terminal Luckfox. Pilih chip di bawah.\n");
}
void termExit() {
  if (termRun) { lfxSD.termStop(); termPrint("\n[dihentikan]\n"); }
  termRun = false; kbVisible = false; kbTarget = nullptr;
}

static void termChip(LGFX_Sprite& s, int x, int y, int w, const char* t, uint16_t bg, int id) {
  nyxAaRR(s, x, y, w, 24, 12, bg);
  s.setTextColor(0xFFFF); s.setCursor(x + (w - (int)strlen(t) * 6) / 2, y + 8); s.print(t);
  if (termHn < 24) { termHx[termHn] = x; termHy[termHn] = y; termHw[termHn] = w; termHid[termHn++] = id; }
}
// jumlah baris chip perintah kategori terpilih (lebar layar berbeda-beda)
static int termRows() {
  int x = 6, rows = 1;
  for (int i = 0; i < TERM_N; i++) {
    if (TERM_CAT[i].cat != termSel) continue;
    int w = strlen(TERM_CAT[i].label) * 6 + 18;
    if (x + w > SCR_W - 6) { x = 6; rows++; }
    x += w + 5;
  }
  return rows;
}
static void termText(LGFX_Sprite& s, int bot) {
  const int cols = min((SCR_W - 10) / 6, 90), vis = (bot - TERM_TOP) / 11;
  const uint16_t green = 0x47E9;
  char line[92], prompt[40];
  snprintf(prompt, sizeof prompt, "%s@luckfox:~$ ", termUser());
  size_t plen = strlen(prompt);
  int total = 0;
  for (int pass = 0; pass < 2; pass++) {                       // 0 = hitung baris, 1 = gambar
    int ln = 0, col = 0, first = total - vis - termScroll / 11; if (first < 0) first = 0;
    bool isPrompt = false;
    for (size_t i = 0; i <= termLen; i++) {
      char ch = '\n';
      if (i < termLen) ch = termBuf[i];
      if (ch == '\t') ch = ' ';
      if (ch == '\n' || col >= cols) {
        if (pass && ln >= first && ln < first + vis) {
          line[col] = 0;
          s.setTextColor(isPrompt ? green : 0xDEFB); s.setCursor(5, TERM_TOP + (ln - first) * 11 + 2); s.print(line);
        }
        ln++; col = 0; isPrompt = false;
        if (ch == '\n') continue;
      }
      if (ch >= 32 && ch < 127) {
        if (col == 0) isPrompt = termLen - i >= plen && !memcmp(termBuf + i, prompt, plen);
        line[col++] = ch;
      }
    }
    total = ln;
    termMax = max(0, (total - vis) * 11);
  }
}

void drawTerm(LGFX_Sprite& s) {
  s.unloadFont(); s.setFont(&lgfx::fonts::Font0); s.setTextSize(1); s.fillScreen(0x0000);
  const uint16_t gray = 0x2945, blue = 0x2B5F, red = 0xD104, dim = 0x52AA, on = 0x0400;
  const int W = SCR_W, half = (W - 18) / 2, by = backY() - 28;
  termHn = 0;
  drawStatusBar(s);
  s.setTextColor(0x47E9); s.setCursor(6, STATUS_H + 9); s.printf("%s@luckfox", termUser());
  termChip(s, W - 56, STATUS_H + 1, 50, "Atur", gray, TB_SET);
  if (termView == TV_SET) {
    s.setTextColor(0xFFFF); s.setCursor(10, TERM_TOP + 20); s.print("Mode bebas (ketik perintah)");
    termChip(s, 10, TERM_TOP + 38, 70, termFree ? "ON" : "OFF", termFree ? red : dim, TB_FREE);
    termChip(s, 6, by, W - 12, "Kembali", gray, TB_CLOSE);
  } else if (termView == TV_WARN) {
    const char* a[] = { "PERINGATAN", "Perintah bebas jalan sebagai root.", "Salah ketik bisa hapus file atau", "bikin Luckfox gagal boot." };
    for (int i = 0; i < 4; i++) { s.setTextColor(i ? 0xFFFF : red); s.setCursor(10, TERM_TOP + 20 + i * 16); s.print(a[i]); }
    char t[16];
    if (termLeft > 0) snprintf(t, sizeof t, "Tunggu %d", termLeft); else strcpy(t, "Aktifkan");
    termChip(s, 6, by, half, "Batal", gray, TB_NO);
    termChip(s, 12 + half, by, half, t, termLeft > 0 ? dim : red, TB_YES);
  } else if (termView == TV_TYPE) {
    termText(s, kbY() - 46);
    s.setTextColor(0x47E9); s.setCursor(5, kbY() - 42); s.printf("$ %s_", termInput.c_str());
    termChip(s, W - 156, kbY() - 28, 60, "Tutup", gray, TB_CLOSE);
    termChip(s, W - 90, kbY() - 28, 84, "Jalankan", blue, TB_RUN);
  } else if (termAsk >= 0) {
    termText(s, by - 30);
    s.setTextColor(red); s.setCursor(8, by - 18); s.printf("Jalankan \"%s\"?", TERM_CAT[termAsk].label);
    termChip(s, 6, by, half, "Batal", gray, TB_NO);
    termChip(s, 12 + half, by, half, "Jalankan", red, TB_YES);
  } else {
    int y = by - termRows() * 28;
    termText(s, y - 34);
    const int cw = (W - 12 - 3 * 5) / 4;
    for (int i = 0; i < 4; i++) termChip(s, 6 + i * (cw + 5), y - 30, cw, TERM_CATN[i], i == termSel ? on : gray, TB_CAT + i);
    int x = 6;
    for (int i = 0; i < TERM_N; i++) {
      if (TERM_CAT[i].cat != termSel) continue;
      int w = strlen(TERM_CAT[i].label) * 6 + 18;
      if (x + w > W - 6) { x = 6; y += 28; }
      termChip(s, x, y, w, TERM_CAT[i].label, TERM_CAT[i].ask ? red : blue, i);
      x += w + 5;
    }
    termChip(s, 6, by, half, termFree ? "Ketik..." : "Ketik (kunci)", termFree ? gray : dim, TB_TYPE);
    termChip(s, 12 + half, by, half, termRun ? "Stop" : "Bersihkan", termRun ? red : gray, termRun ? TB_STOP : TB_CLEAR);
  }
  if (kbVisible) drawKb(s); else drawBack(s);
  drawToast(s);
}

static void termHit(int id) {
  needRedraw = true;
  if (id < TERM_N) { if (TERM_CAT[id].ask) termAsk = id; else termExec(TERM_CAT[id].cmd); }
  else if (id >= TB_CAT && id < TB_CAT + 4) termSel = id - TB_CAT;
  else if (id == TB_SET) { termView = TV_SET; termAsk = -1; kbVisible = false; kbTarget = nullptr; }
  else if (id == TB_CLOSE) { termView = TV_MAIN; kbVisible = false; kbTarget = nullptr; }
  else if (id == TB_STOP) lfxSD.termStop();
  else if (id == TB_CLEAR) { termLen = 0; termScroll = 0; }
  else if (id == TB_FREE) { if (termFree) termFree = false; else { termView = TV_WARN; termWarnMs = millis(); termLeft = 5; } }
  else if (id == TB_TYPE) {
    if (!termFree) termView = TV_SET;
    else { termView = TV_TYPE; kbTarget = &termInput; kbVisible = true; kbMode = KB_LOWER; }
  }
  else if (id == TB_NO) { termAsk = -1; termView = TV_MAIN; }
  else if (id == TB_YES) {
    if (termView == TV_WARN) { if (termLeft == 0) { termFree = true; termView = TV_MAIN; } }
    else if (termAsk >= 0) { int a = termAsk; termAsk = -1; termExec(TERM_CAT[a].cmd); }
  }
  else if (id == TB_RUN && termFree && termInput.length() && termInput.length() < 200) { termExec(termInput.c_str()); termInput = ""; }
}
static bool termFind(int x, int y) {
  for (int i = 0; i < termHn; i++)
    if (x >= termHx[i] && x < termHx[i] + termHw[i] && y >= termHy[i] - 2 && y < termHy[i] + 26) { termHit(termHid[i]); return true; }
  return false;
}
void termTouch(int x, int y, bool held, bool isNew) {
  if (kbVisible) {
    if (!isNew) return;
    if (y >= kbY() - 2) kbTouch(x, y); else termFind(x, y);
    needRedraw = true; return;
  }
  if (isNew) {
    if (isBack(x, y)) { navBack(); return; }
    termDown = true; termMoved = false; termX0 = x; termY0 = termLy = y; return;
  }
  if (!termDown) return;
  if (held) {
    if (abs(y - termY0) > 8) termMoved = true;
    if (termMoved) { termScroll = constrain(termScroll + (y - termLy), 0, termMax); termLy = y; needRedraw = true; }
    return;
  }
  termDown = false;
  if (!termMoved) termFind(termX0, termY0);      // saat dilepas koordinat = 0,0, pakai posisi awal
}
#endif
