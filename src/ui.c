/* SPDX-License-Identifier: GPL-3.0-only */
/* btdsp: the screens and the panel.
 *
 *   HOME  home: Bluetooth, profile, meters     EDIT  the EQ: curve and the selected band
 *   FX    profiles: load / store               GLO   settings (again: system info)
 *   PLAY  bypass (A/B), its LED lit = DSP on   REC   reset meters and counters
 *   SAVE  store (profiles: into the slot under the cursor; elsewhere: everything now)
 *   PRESETS encoder: the previous / next profile, from any screen     MASTER knob: volume
 *   EQ:   SELECT / ALGORITHM / OCT- OCT+ the band, KNOB1 frequency, KNOB2 gain, KNOB3 Q, KNOB4 type,
 *         SEL or keys 1..5 (the first five) band on / off
 *   lists: SELECT moves, SEL picks, KNOB1 / ALGORITHM change a value
 *
 * The screen is sent row by row (~0.3 ms a row): only what changed is drawn, meters at ~12 Hz. */
#include "app.h"

#define C_BG RGB(8, 10, 14)
#define C_BAR RGB(20, 25, 34)
#define C_CARD RGB(26, 33, 44)
#define C_LINE RGB(42, 52, 66)
#define C_DIM RGB(170, 180, 194) /* labels and hints: light grey, readable */
#define C_FAINT RGB(110, 122, 138)
#define C_TXT WHITE
#define C_ACC RGB(255, 138, 31)
#define C_SEL RGB(58, 36, 16)
#define C_BT RGB(77, 184, 255)
#define C_OK RGB(79, 224, 138)
#define C_WARN RGB(255, 198, 46)
#define C_BAD RGB(255, 90, 79)
#define C_PURPLE RGB(200, 120, 255)
#define C_INK RGB(6, 18, 28) /* text on a coloured field */
static const uint16_t BAND_COL[EQ_BANDS] = {RGB(255, 110, 80), RGB(255, 200, 60), RGB(110, 230, 110), RGB(70, 190, 255), RGB(200, 120, 255)};

#define HDR_H 22
#define FOOT_Y 218
#define ROW_H 23
#define LIST_Y 26
#define LIST_ROWS 8

static int full, body, status_key = -1, toast_shown;
static uint32_t toast_drawn; /* the toast_until the footer shows */
static uint32_t body_at, meter_at, info_at;

/* ---- text helpers */
static char *put(char *b, const char *s) {
  while (*s) {
    *b++ = *s++;
  }
  *b = 0;
  return b;
}
static char *put_uint(char *b, uint32_t v) {
  char t[11];
  int n = 0;
  do {
    t[n++] = (char)('0' + v % 10);
    v /= 10;
  } while (v);
  while (n) {
    *b++ = t[--n];
  }
  *b = 0;
  return b;
}
static char *put_fixed(char *b, int32_t v, uint32_t div, int sign) { /* v / div, one decimal per digit of div */
  uint32_t a = v < 0 ? (uint32_t)-v : (uint32_t)v, ip = a / div, fp = a % div;
  if (v < 0) {
    *b++ = '-';
  } else if (sign) {
    *b++ = '+';
  }
  b = put_uint(b, ip);
  *b++ = '.';
  for (uint32_t d = div / 10; d; d /= 10) {
    *b++ = (char)('0' + fp / d % 10);
  }
  *b = 0;
  return b;
}
void fmt_db2(char *b, int g2) { put_fixed(b, g2 * 5, 10, 1); }
void fmt_db10(char *b, int32_t d10) { put_fixed(b, d10, 10, 1); }
void fmt_q(char *b, unsigned q100) { put_fixed(b, (int32_t)q100, 100, 0); }
void fmt_hz(char *b, unsigned hz) {
  if (hz < 1000) {
    put_uint(b, hz);
  } else if (hz < 10000) {
    put(put_fixed(b, (int32_t)(hz + 50) / 100, 10, 0), "K");
  } else {
    put(put_uint(b, (hz + 500) / 1000), "K");
  }
}

/* ---- drawing helpers */
/* small text, UTF-8: the font is ASCII; a German umlaut is its letter with two dots set on it. Returns the x after */
static int txt(int x, int y, const char *s, uint16_t c) {
  char one[2] = {0, 0};
  for (; *s; s++) {
    uint8_t ch = (uint8_t)*s;
    int dots = 0;
    if (ch == 0xC3 && s[1]) {
      uint8_t d = (uint8_t)*++s;
      ch = d == 0xA4 ? 'a' : d == 0xB6 ? 'o' : d == 0xBC ? 'u' : d == 0x84 ? 'A' : d == 0x96 ? 'O' : d == 0x9C ? 'U' : '?';
      dots = ch == '?' ? 0 : ch >= 'a' ? 2 : 1;
    }
    one[0] = (char)ch;
    text(x, y, one, c, FONT_SMALL);
    if (dots) {
      int dy = dots == 2 ? 2 : 0, dh = dots == 2 ? 2 : 1;
      rect(x + 2, y + dy, 1, dh, c);
      rect(x + 5, y + dy, 1, dh, c);
    }
    x += 8;
  }
  return x;
}
static int txt_w(const char *s) {
  int n = 0;
  for (; *s; s++) {
    n += ((uint8_t)*s & 0xC0) != 0x80;
  }
  return n * 8;
}
static void txt_r(int xr, int y, const char *s, uint16_t c) { txt(xr - txt_w(s), y, s, c); }
static void txt_c(int xc, int y, const char *s, uint16_t c) { txt(xc - txt_w(s) / 2, y, s, c); }
static void big(int x, int y, const char *s, uint16_t c) { text(x, y, s, c, FONT_BIG); }
static void area(int y0, int y1) { rect(0, y0, SCREEN_W, y1 - y0, C_BG); }
static void rrect(int x, int y, int w, int h, int r, uint16_t c) { /* filled, round corners */
  for (int i = 0; i < r; i++) {
    int dy = r - i, dx = 0;
    while ((dx + 1) * (dx + 1) + dy * dy <= r * r + r) {
      dx++;
    }
    rect(x + r - dx, y + i, w - 2 * (r - dx), 1, c);
    rect(x + r - dx, y + h - 1 - i, w - 2 * (r - dx), 1, c);
  }
  rect(x, y + r, w, h - 2 * r, c);
}
static void rframe(int x, int y, int w, int h, int r, uint16_t line_c, uint16_t fill) { /* a one pixel outline */
  rrect(x, y, w, h, r, line_c);
  rrect(x + 1, y + 1, w - 2, h - 2, r - 1, fill);
}
enum { IC_BT, IC_EQ, IC_USB };
static const uint32_t ICON[3][20] = {
    {0x00000, 0x00600, 0x00700, 0x00780, 0x007C0, 0x066E0, 0x076E0, 0x03FC0, 0x01F80, 0x00F00, 0x00F00, 0x01F80, 0x03FC0, 0x076E0, 0x066E0, 0x007C0, 0x00780, 0x00700, 0x00600, 0x00000}, /* BT */
    {0x00000, 0x00000, 0x0C630, 0x0C630, 0x0C630, 0x0DFB0, 0x0DFB0, 0x0DFB0, 0x0C630, 0x0C6FC, 0x0C6FC, 0x3F6FC, 0x3F630, 0x3F630, 0x0C630, 0x0C630, 0x0C630, 0x0C630, 0x00000, 0x00000}, /* EQ */
    {0x00000, 0x00000, 0x03FE0, 0x07FF0, 0x06030, 0x06DB0, 0x06DB0, 0x06DB0, 0x06030, 0x06030, 0x07FF0, 0x03FE0, 0x018C0, 0x018C0, 0x01FC0, 0x01FC0, 0x00600, 0x00600, 0x00600, 0x00000}, /* USB */
};
static void icon(int x, int y, int n, uint16_t c) { /* 20 x 20, one bit */
  for (int r = 0; r < 20; r++) {
    for (int k = 0; k < 20; k++) {
      if (ICON[n][r] >> (19 - k) & 1u) {
        pixel(x + k, y + r, c);
      }
    }
  }
}
static void nice_name(int p, char out[12]) { /* "WARM" -> "Warm", "USER 01" -> "User 01" */
  profile_name(p, out);
  for (int i = 1; out[i]; i++) {
    if (out[i] >= 'A' && out[i] <= 'Z' && out[i - 1] != ' ') {
      out[i] = (char)(out[i] + 32);
    }
  }
}
static char *put_end(char *p) {
  while (*p) {
    p++;
  }
  return p;
}

/* ---- header and footer */
static const char *const SCREEN_NAME[LANG_COUNT][SCR_COUNT] = {{"Home", "Equalizer", "Profiles", "Menu", "USB details", "System"},
                                                               {"Start", "Equalizer", "Profile", "Menü", "USB-Details", "System"}};
static const char *const TYPE_LABEL[LANG_COUNT][EQ_TYPES] = {{"Peak", "LowShelf", "HiShelf", "Highpass", "Lowpass"},
                                                             {"Peak", "LowShelf", "HiShelf", "Hochpass", "Tiefpass"}};
static int settings_count(void);
static void draw_header(void) { /* the page's name; right: what matters on this page */
  char b[24], *p;
  uint16_t c = C_DIM;
  static const uint16_t PAGE_COL[SCR_COUNT] = {C_BT, C_ACC, C_PURPLE, C_DIM, C_OK, C_DIM};
  rect(0, 0, SCREEN_W, HDR_H, C_BAR);
  const char *name = SCREEN_NAME[app.s.lang][app.screen];
  rrect(4, 3, txt_w(name) + 12, 16, 4, PAGE_COL[app.screen]); /* every page has its colour */
  txt(10, 3, name, C_INK);
  b[0] = 0;
  switch (app.screen) {
  case SCR_MAIN:
    if (app.s.bypass) {
      put(b, "Bypass");
      c = C_BAD;
    } else {
      nice_name(app.s.profile, b);
      put(put_end(b), app.s.modified ? "*" : "");
      c = app.s.eq_on ? C_ACC : C_DIM;
    }
    break;
  case SCR_EQ:
    p = put(b, "K4 ");
    put(p, TYPE_LABEL[app.s.lang][app.s.work.band[app.s.sel_band].type]);
    break;
  case SCR_PROFILES:
    p = put_uint(b, PROFILE_COUNT);
    put(p, L(" slots", " Plätze"));
    c = C_FAINT;
    break;
  case SCR_SETTINGS:
    p = put_uint(b, (uint32_t)app.cursor[SCR_SETTINGS] + 1u);
    p = put(p, "/");
    put_uint(p, (uint32_t)settings_count());
    c = C_FAINT;
    break;
  case SCR_USB:
    put(b, app.bt_state >= BTS_CONNECTED   ? "BT ok"
           : app.bt_state == BTS_WAITING  ? L("BT waiting", "BT wartet")
           : app.bt_state == BTS_STARTING ? L("BT starting", "BT startet")
                                          : L("BT off", "BT aus"));
    c = app.bt_state >= BTS_CONNECTED ? C_OK : app.bt_state == BTS_WAITING ? C_BT : app.bt_state == BTS_STARTING ? C_WARN : C_FAINT;
    break;
  default:
    put(b, APP_VER);
    c = C_ACC;
    break;
  }
  txt_r(232, 3, b, c);
}
static void draw_footer(void) { /* the keys that do something here, as key caps; or the toast */
  static const char *const FOOT[LANG_COUNT][SCR_COUNT][6] = {
      {{"EDIT", "EQ", "FX", "Profile", "GLO", "Menu"}, {"K1-4", "value", "SEL", "on/off"}, {"SEL", "load", "SAVE", "store"},
       {"SEL", "pick", "K1", "change"}, {"K1", "output", "SEL", "retry", "REC", "2x"}, {"REC", "count 0", "GLO", "back"}},
      {{"EDIT", "EQ", "FX", "Profil", "GLO", "Menü"}, {"K1-4", "Wert", "SEL", "an/aus"}, {"SEL", "laden", "SAVE", "sichern"},
       {"SEL", "wählen", "K1", "ändern"}, {"K1", "Ausgang", "SEL", "neu", "REC", "2x"}, {"REC", "Zähler 0", "GLO", "zurück"}}};
  static const char *const F_HOME[LANG_COUNT][6] = {{"K1", "output", "EDIT", "EQ", "GLO", "Menu"}, {"K1", "Ausgang", "EDIT", "EQ", "GLO", "Menü"}};
  static const char *const F_UOFF[LANG_COUNT][6] = {{"SEL", "host on", "K1", "output"}, {"SEL", "Host an", "K1", "Ausgang"}};
  static const char *const F_UERR[LANG_COUNT][6] = {{"SEL", "retry", "REC", "2x exit"}, {"SEL", "neu", "REC", "2x Ende"}};
  const int lg = app.s.lang;
  const char *const *k = FOOT[lg][app.screen];
  rect(0, FOOT_Y, SCREEN_W, SCREEN_H - FOOT_Y, C_BAR);
  toast_shown = (int32_t)(app.toast_until - millis()) > 0;
  toast_drawn = app.toast_until;
  if (toast_shown) {
    txt_c(SCREEN_W / 2, FOOT_Y + 3, app.toast, C_ACC);
    return;
  }
  if (app.screen == SCR_MAIN && app.uh.state == UH_RUN && app.uh.ch > 2) {
    k = F_HOME[lg];
  } else if (app.screen == SCR_USB && app.uh.state != UH_RUN) {
    k = app.uh.state == UH_OFF || app.uh.state == UH_PC ? F_UOFF[lg] : F_UERR[lg];
  }
  for (int i = 0, x = 6; i < 6 && k[i]; i += 2) {
    int w = txt_w(k[i]) + 8;
    rframe(x, FOOT_Y + 3, w, 16, 3, C_FAINT, C_BAR);
    txt(x + 4, FOOT_Y + 3, k[i], C_TXT);
    x = txt(x + w + 4, FOOT_Y + 3, k[i + 1], C_DIM) + 8;
  }
}

/* ---- USB output pair (also on the home screen) */
static int usb_pairs(void) { /* the pairs to choose from: the card's, or 8 while none plays */
  int n = app.uh.state == UH_RUN && app.uh.ch ? app.uh.ch / 2 : 8;
  return n < 1 ? 1 : n;
}
static char *put_pair(char *b, int pair) {
  if (pair == USB_PAIR_ALL) {
    return put(b, L("ALL", "ALLE"));
  }
  b = put_uint(b, (uint32_t)pair * 2u + 1u);
  b = put(b, "/");
  return put_uint(b, (uint32_t)pair * 2u + 2u);
}
static void usb_output_set(int pair) {
  app.s.usb_pair = (uint8_t)pair;
  usbh_output(pair == USB_PAIR_ALL ? UH_ALL : pair);
  app_changed();
  body = 1;
}
static void usb_output_step(int dir) { /* 1/2, 3/4, ... ALL, round */
  int n = usb_pairs(), cur = app.s.usb_pair == USB_PAIR_ALL ? n : app.s.usb_pair;
  cur = cur > n ? 0 : cur;
  cur = (cur + n + 1 + (dir > 0 ? 1 : -1)) % (n + 1);
  usb_output_set(cur == n ? USB_PAIR_ALL : cur);
}
static int usb_cur_pair(void) { /* the pair that plays (what usbh.c does when the card has no such pair: the first) */
  int pair = app.s.usb_pair;
  if (app.uh.state == UH_RUN && pair != USB_PAIR_ALL && pair * 2 >= app.uh.ch) {
    pair = 0;
  }
  return pair;
}

/* ---- HOME: guided. Top: the three stations of the sound. Middle: the next step as one big field, SEL does it
 * (Bluetooth on -> start the USB card -> it plays). Below: the meters, or a line of help. */
static void go(int scr);
static int home_metering(void) {
  int us = app.uh.state;
  return app.bt_state == BTS_PLAYING && !app.bt_hold && (us == UH_RUN || us == UH_OFF);
}
static int meter_x(int32_t d10) { /* -48 .. 0 dB over 188 px */
  d10 = d10 < -480 ? -480 : d10 > 0 ? 0
                                    : d10;
  return (int)((d10 + 480) * 47 / 120);
}
static void bar(int y, int32_t d10) {
  int n = meter_x(d10), g = meter_x(-60), w = meter_x(-10);
  rect(44, y, 188, 8, C_LINE);
  rect(44, y, n < g ? n : g, 8, C_OK);
  if (n > g) {
    rect(44 + g, y, (n < w ? n : w) - g, 8, C_WARN);
  }
  if (n > w) {
    rect(44 + w, y, n - w, 8, C_BAD);
  }
}
static void draw_meters(void) {
  char b[32], *p;
  if (!home_metering()) {
    return;
  }
  area(172, FOOT_Y);
  txt(8, 172, "In", C_DIM);
  bar(176, app.m_in[0]);
  txt(8, 186, "Out", C_DIM);
  bar(190, app.m_out[0]);
  p = put(b, "GR ");
  fmt_db10(p, app.gr10);
  put(put_end(b), " dB");
  txt(8, 200, b, app.gr10 < -5 ? C_WARN : C_DIM);
  if ((int32_t)(app.clip_until - millis()) > 0) {
    txt(104, 200, "CLIP", C_BAD);
  }
  if (app.uh.state == UH_RUN) {
    txt_r(232, 200, L("FM-1 muted", "FM-1 stumm"), C_FAINT);
  } else {
    p = put(b, "Vol ");
    p = put_uint(p, master_knob() * 100u / 1023u);
    put(p, "%");
    txt_r(232, 200, b, C_DIM);
  }
}
static void node(int i, int mode, uint16_t c) { /* a station: 0 to come (thin ring), 1 at work (ring), 2 done (filled) */
  static const uint8_t CX[3] = {21, 120, 219};
  int x = CX[i] - 13, m = mode ? 2 : 1;
  rrect(x, 27, 26, 26, 13, c);
  if (mode < 2) {
    rrect(x + m, 27 + m, 26 - 2 * m, 26 - 2 * m, 13 - m, C_BG);
  }
  icon(CX[i] - 10, 30, i, mode == 2 ? C_INK : mode ? c : C_FAINT);
}
static void hero(int solid, uint16_t c, const char *cap, const char *word, const char *ln, int sel) {
  if (solid) {
    rrect(8, 78, 224, 92, 8, c);
  } else {
    rframe(8, 78, 224, 92, 8, c, C_CARD);
  }
  txt(18, 84, cap, solid ? C_INK : C_DIM);
  big(18, 100, word, solid ? C_INK : c);
  txt(18, 138, ln, solid ? C_INK : C_TXT);
  if (sel) { /* the key that does it */
    if (solid) {
      rrect(180, 134, 42, 24, 5, C_INK);
    } else {
      rframe(180, 134, 42, 24, 5, C_FAINT, C_CARD);
    }
    txt(189, 138, "SEL", C_TXT);
  }
}
static char *put_khz(char *p, uint32_t rate) {
  p = put_uint(p, rate / 1000);
  if (rate % 1000) {
    p = put(p, L(".", ","));
    p = put_uint(p, rate / 100 % 10);
  }
  return put(p, " kHz");
}
static void draw_home(void) {
  static const char *const UD[LANG_COUNT][UD_DEEP + 1] = {
      {"", "port reset", "port off", "no answer", "address", "descriptor", "low speed", "no audio", "configuration", "format refused", "too many hubs"},
      {"", "Port-Reset", "Port aus", "keine Antwort", "Adresse", "Beschreibung", "Low-Speed", "kein Audio", "Konfiguration", "Format abgelehnt", "zu viele Hubs"}};
  char b[48], l[32], *p;
  const usbh_info_t *u = &app.uh;
  const char *h1 = "", *h2 = "";
  int st = app.bt_state, hold = app.bt_hold, us = u->state, bt = st >= BTS_CONNECTED;
  int urun = us == UH_RUN, uerr = us == UH_NOAUDIO || us == UH_LOWSPEED, uoff = us == UH_OFF || us == UH_PC;
  uint16_t h1c = C_FAINT;
  draw_header();
  area(HDR_H, home_metering() ? 172 : FOOT_Y);
  /* the stations */
  rect(34, 39, 73, 3, bt ? C_OK : C_LINE);
  rect(133, 39, 73, 3, bt && urun ? C_OK : uerr ? C_BAD : C_LINE);
  node(0, bt || hold ? 2 : st == BTS_OFF ? 0 : 1, bt ? C_OK : st == BTS_OFF && !hold ? C_LINE : C_BT);
  node(1, bt ? 2 : 0, bt ? (app.s.bypass ? C_DIM : C_OK) : C_LINE);
  node(2, urun || uerr || (uoff && bt) ? 2 : uoff ? 0 : 1, urun ? C_OK : uerr ? C_BAD : uoff ? (bt ? C_ACC : C_LINE) : C_WARN);
  txt(8, 56, L("Phone", "Handy"), st == BTS_OFF && !hold ? C_FAINT : C_TXT);
  txt_c(120, 56, "FM-1", bt ? C_TXT : C_FAINT);
  txt_r(232, 56, L("Card", "Karte"), uoff && !bt ? C_FAINT : C_TXT);
  /* the next step */
  if (hold) { /* after power-on: nothing connects until the user says so */
    hero(1, C_BT, L("Step 1 of 2", "Schritt 1 von 2"), "BLUETOOTH", L("connect", "verbinden"), 1);
    h1 = L("Until then the phone stays", "Das Handy bleibt solange"), h2 = L("with its other device.", "bei seinem anderen Gerät.");
  } else if (st == BTS_OFF) {
    hero(0, C_FAINT, L("Bluetooth is off", "Bluetooth ist aus"), L("BT OFF", "BT AUS"), L("switch on", "einschalten"), 1);
  } else if (st == BTS_STARTING) {
    hero(0, C_BT, "Bluetooth", L("STARTING", "STARTET"), L("radio starting ...", "Funk startet ..."), 0);
  } else if (st == BTS_WAITING) {
    hero(0, C_BT, L("Bluetooth is on", "Bluetooth ist an"), L("PAIRING", "KOPPELN"), L("Phone: " APP_BT_NAME, "Am Handy: " APP_BT_NAME), 0);
    h1 = uoff   ? L("SEL: start the USB card now", "SEL: USB-Karte schon starten")
         : urun ? L("The USB card is ready.", "USB-Karte ist bereit.")
         : uerr ? L("Card: error (GLO 2x)", "Karte: Fehler (GLO 2x)")
                : L("Looking for the card ...", "Karte wird gesucht ...");
  } else if (us == UH_PC) {
    hero(0, C_BAD, L("USB is on a computer", "USB hängt am Computer"), "COMPUTER", L("unplug, then SEL", "abziehen, dann SEL"), 1);
  } else if (uoff) {
    hero(1, C_ACC, st == BTS_PLAYING ? L("Playing on the headphones", "Ton läuft am Kopfhörer") : L("Step 2 of 2", "Schritt 2 von 2"), L("USB CARD", "USB-KARTE"),
         L("start", "starten"), 1);
    h1 = L("Start the music on the phone", "Musik am Handy starten"), h1c = C_DIM, h2 = L("The hub needs its own power.", "Hub braucht ein Netzteil.");
  } else if (uerr) {
    static const char HEX[] = "0123456789ABCDEF";
    p = b;
    for (int k = 12; k >= 0; k -= 4) {
      *p++ = HEX[(u->vid >> k) & 15];
    }
    *p++ = ':';
    for (int k = 12; k >= 0; k -= 4) {
      *p++ = HEX[(u->pid >> k) & 15];
    }
    p = put(p, L("  level ", "  Ebene "));
    p = put_uint(p, u->diag_depth);
    p = put(p, " Port ");
    put_uint(p, u->diag_port);
    hero(1, C_BAD, b, us == UH_LOWSPEED ? "LOW-SPEED" : L("NO AUDIO", "KEIN AUDIO"), u->diag && u->diag <= UD_DEEP ? UD[app.s.lang][u->diag] : UD[app.s.lang][UD_NOAUDIO], 1);
    h1 = L("The headphone output plays.", "Kopfhörer-Ausgang läuft."), h1c = C_DIM, h2 = L("SEL: retry  GLO 2x: details", "SEL: neu   GLO 2x: Details");
  } else if (!urun) {
    p = put_uint(l, u->hubs);
    put(p, L(" hubs found", " Hubs gefunden"));
    hero(0, C_WARN, L("USB host is on", "USB-Host ist an"), us == UH_ENUM ? L("CONNECTING", "VERBINDE") : L("SEARCHING", "SUCHE ..."),
         u->hubs ? l : L("plug in the card", "Karte anstecken"), 1);
    h1 = L("Plug the card into the hub.", "Karte am Hub anstecken."), h1c = C_DIM, h2 = L("SEL: search again", "SEL: neu suchen");
    if (u->diag && u->diag <= UD_DEEP) { /* a device behind the hubs that did not work: which, and where it stopped */
      static const char HEX[] = "0123456789ABCDEF";
      p = b;
      for (int k = 12; k >= 0; k -= 4) {
        *p++ = HEX[(u->vid >> k) & 15];
      }
      *p++ = ':';
      for (int k = 12; k >= 0; k -= 4) {
        *p++ = HEX[(u->pid >> k) & 15];
      }
      p = put(p, " ");
      put(p, UD[app.s.lang][u->diag]);
      p = put(l, L("Level ", "Ebene "));
      p = put_uint(p, u->diag_depth);
      p = put(p, " Port ");
      p = put_uint(p, u->diag_port);
      put(p, L("  SEL: retry", "  SEL: neu"));
      h1 = b, h1c = C_WARN, h2 = l;
    }
  } else {
    p = put_khz(b, u->rate);
    p = put(p, "  ");
    p = put_uint(p, u->bits);
    put(p, " Bit");
    int n = 0;
    for (; n < 12 && u->name[n]; n++) {
      l[n] = u->name[n];
    }
    p = put(l + n, n ? "  " : "");
    p = put(p, L("Out ", "Aus "));
    if (u->ch <= 2) {
      put(p, u->ch == 1 ? "Mono" : "1/2");
    } else {
      put_pair(p, usb_cur_pair());
    }
    if (st == BTS_PLAYING) {
      hero(1, C_OK, b, L("PLAYING", "SPIELT"), l, 0);
    } else {
      hero(0, C_OK, l, L("READY", "BEREIT"), L("Start music on the phone", "Musik am Handy starten"), 0);
    }
  }
  if (!home_metering()) {
    txt(8, 178, h1, h1c);
    txt(8, 196, h2, C_FAINT);
  }
}
static void home_input(void) { /* SEL does the step the big field shows; KNOB1 / OCT the card's output pair */
  int us = app.uh.state, d = encoder(ENC_KNOB1) + button_pressed(BTN_OCT_UP) - button_pressed(BTN_OCT_DOWN);
  if (d && us == UH_RUN && app.uh.ch > 2) {
    usb_output_step(d);
  }
  if (!button_pressed(BTN_SEL)) {
    return;
  }
  if (app.bt_hold) {
    app_bt_confirm();
  } else if (app.bt_state == BTS_OFF) {
    app_bt_set(1);
    app_changed();
  } else if (us == UH_OFF || us == UH_PC) {
    usbh_enable(1);
    app_toast(L("USB host on", "USB-Host an"));
  } else if (us != UH_RUN) {
    usbh_reconnect();
    app_toast(L("Searching again", "Neu suchen"));
  } else {
    go(SCR_USB);
  }
  app.uh_at = 0;
  full = 1;
}

/* ---- EQ */
#define G_Y0 24
#define G_H 108
#define G_MID (G_Y0 + G_H / 2)
static int freq_x(unsigned f) { /* log 20 Hz .. 20 kHz over 0..238 */
  int32_t l = (int32_t)ilog2_q16(f) - 283242; /* log2(f / 20), Q16 */
  return (int)(l * 238 / 653118);             /* / log2(1000) (32-bit: l * 238 < 2^28) */
}
static int db10_y(int32_t d10) {
  int y = G_MID - (int)(d10 * 7 / 20); /* 3.5 px per dB */
  return y < G_Y0 ? G_Y0 : y > G_Y0 + G_H - 1 ? G_Y0 + G_H - 1
                                              : y;
}
static void draw_graph(void) {
  static const uint16_t FG[] = {50, 100, 200, 500, 1000, 2000, 5000, 10000};
  rect(0, G_Y0, SCREEN_W, G_H, C_BG);
  for (unsigned i = 0; i < sizeof FG / sizeof FG[0]; i++) {
    rect(freq_x(FG[i]), G_Y0, 1, G_H, C_LINE);
  }
  for (int d = -12; d <= 12; d += 6) {
    rect(0, db10_y(d * 10), SCREEN_W, 1, d ? C_LINE : C_FAINT);
  }
  txt(freq_x(100) + 3, G_Y0 + G_H - 18, "100", C_FAINT);
  txt(freq_x(1000) + 3, G_Y0 + G_H - 18, "1K", C_FAINT);
  txt_r(freq_x(10000) - 3, G_Y0 + G_H - 18, "10K", C_FAINT);
  txt(3, G_Y0 + 2, "+12", C_FAINT);
  uint16_t cc = app.s.bypass || !app.s.eq_on ? C_DIM : C_ACC;
  for (int i = 1; i < CURVE_POINTS; i++) {
    int x0 = (i - 1) * 2, x1 = i * 2, y0 = db10_y(app.curve[i - 1]), y1 = db10_y(app.curve[i]);
    line(x0, y0, x1, y1, cc);
    line(x0, y0 + 1, x1, y1 + 1, cc); /* two pixels thick */
  }
  for (int k = 0; k < EQ_BANDS; k++) {
    const eq_band_t *b = &app.s.work.band[k];
    int x = freq_x(b->freq), y = b->type >= EQ_HPF ? G_MID : db10_y(b->gain2 * 5);
    x = x < 6 ? 6 : x > 233 ? 233
                             : x;
    rect(x - 3, y - 3, 7, 7, b->on ? BAND_COL[k] : C_BG);
    frame(x - 3, y - 3, 7, 7, BAND_COL[k]);
    if (k == app.s.sel_band) {
      frame(x - 6, y - 6, 13, 13, C_TXT);
    }
  }
}
static void draw_band(void) {
  char b[24];
  int sel = app.s.sel_band;
  const eq_band_t *bd = &app.s.work.band[sel];
  draw_header(); /* (the type is up there) */
  area(G_Y0 + G_H, FOOT_Y);
  for (int k = 0; k < EQ_BANDS; k++) { /* the five bands as tabs */
    int x = 8 + k * 45, on = app.s.work.band[k].on;
    if (k == sel) {
      rframe(x, 136, 43, 18, 3, C_ACC, C_SEL);
    } else {
      rrect(x, 136, 43, 18, 3, C_CARD);
    }
    rect(x + 6, 141, 8, 8, BAND_COL[k]);
    if (!on) {
      rect(x + 7, 142, 6, 6, k == sel ? C_SEL : C_CARD);
    }
    b[0] = (char)('1' + k), b[1] = 0;
    txt(x + 20, 137, b, on ? C_TXT : C_FAINT);
  }
  txt(8, 158, "Freq", C_DIM);
  txt(84, 158, "Gain", C_DIM);
  txt(168, 158, "Q", C_DIM);
  uint16_t vc = bd->on ? C_TXT : C_FAINT;
  fmt_hz(b, bd->freq);
  big(8, 176, b, vc);
  if (bd->type >= EQ_HPF) {
    big(84, 176, "--", C_FAINT);
  } else {
    fmt_db2(b, bd->gain2);
    big(84, 176, b, vc);
  }
  fmt_q(b, bd->q100);
  big(168, 176, b, vc);
}

/* ---- lists */
static void list_row(int r, int sel, const char *left, uint16_t lc, const char *right, uint16_t rc) {
  int y = LIST_Y + r * ROW_H;
  rect(0, y, 234, ROW_H, C_BG);
  if (sel) {
    rrect(4, y, 228, ROW_H - 1, 4, C_SEL);
    rect(4, y + 4, 3, 14, C_ACC);
  }
  txt(14, y + 3, left, lc);
  if (right) {
    txt_r(224, y + 3, right, rc);
  }
}
static void list_toggle(int r, int on) {
  int y = LIST_Y + r * ROW_H;
  rrect(196, y + 5, 28, 12, 6, on ? C_OK : C_LINE);
  rrect(on ? 214 : 198, y + 7, 8, 8, 4, on ? C_BG : C_FAINT);
}
static int list_top(int cursor, int n) {
  int top = cursor - LIST_ROWS / 2;
  top = top > n - LIST_ROWS ? n - LIST_ROWS : top;
  return top < 0 ? 0 : top;
}
static void list_scroll(int top, int n) { /* where the window is in the list */
  int h = LIST_ROWS * ROW_H;
  rect(234, LIST_Y, 6, h, C_BG);
  rect(235, LIST_Y, 2, h, C_LINE);
  rect(235, LIST_Y + h * top / n, 2, h * LIST_ROWS / n, C_FAINT);
}
static void draw_profiles(void) {
  int c = app.cursor[SCR_PROFILES], top = list_top(c, PROFILE_COUNT);
  char nm[16];
  for (int r = 0; r < LIST_ROWS; r++) {
    int i = top + r, cur = i == app.s.profile, ok = profile_valid(i);
    nice_name(i, nm);
    put(put_end(nm), cur && app.s.modified ? " *" : "");
    list_row(r, i == c, nm, !ok ? C_FAINT : cur ? C_ACC : C_TXT, cur ? L("loaded", "geladen") : i < FACTORY_COUNT ? L("factory", "Werk") : ok ? 0 : L("empty", "leer"), cur ? C_ACC : C_FAINT);
  }
  list_scroll(top, PROFILE_COUNT);
}

enum { ST_LANG, ST_BT, ST_BTAUTO, ST_USBHOST, ST_SOURCE, ST_LIMITER, ST_HEADROOM, ST_EQ, ST_IN, ST_OUT, ST_USB, ST_AUTOSAVE, ST_SAVE, ST_BTRESTART, ST_INFO, ST_PC, ST_RESET, ST_COUNT };
static int settings_count(void) { return ST_COUNT; }
/* (the language's own row names itself in both: whoever cannot read the one finds the other) */
static const char *const ST_LABEL[LANG_COUNT][ST_COUNT] = {
    {"Language/Sprache", "Bluetooth", "BT at power-on", "USB details", "Source", "Limiter", "Auto headroom", "Equalizer", "Input", "Output",
     "USB level", "Auto save", "Save now", "Restart BT", "System", "Back to PC", "Factory reset"},
    {"Sprache/Language", "Bluetooth", "BT beim Start", "USB-Details", "Quelle", "Limiter", "Auto-Headroom", "Equalizer", "Eingang", "Ausgang",
     "USB-Pegel", "Auto-Speichern", "Jetzt speichern", "BT neu starten", "System", "Zurück zum PC", "Werkseinstellung"}};
static int setting_switch(int i) { /* -1: not a switch; else off / on */
  const settings_t *s = &app.s;
  return i == ST_BT ? (app.bt_hold ? -1 : s->bt_on) : i == ST_HEADROOM ? s->auto_headroom : i == ST_EQ ? s->eq_on : i == ST_AUTOSAVE ? s->autosave : -1;
}
static void setting_value(int i, char *b) {
  static const char *const SRC[SRC_COUNT] = {"Bluetooth", "USB", "BT + USB"};
  static const char *const LIM[LIM_COUNT] = {0, "0.0 dB", "-0.5 dB", "-1.0 dB", "-3.0 dB"};
  static const char *const USB[LANG_COUNT][3] = {{"fixed", "as master", "off"}, {"fest", "wie Master", "aus"}};
  const settings_t *s = &app.s;
  b[0] = 0;
  switch (i) {
  case ST_LANG: put(b, s->lang == LANG_DE ? "Deutsch" : "English"); break;
  case ST_BT: put(b, L("waiting", "wartet")); break;
  case ST_BTAUTO: put(b, s->bt_auto ? L("at once", "sofort") : L("ask", "fragen")); break;
  case ST_SOURCE: put(b, SRC[s->source]); break;
  case ST_IN:
  case ST_OUT:
    fmt_db2(b, i == ST_IN ? s->in_gain2 : s->out_gain2);
    put(put_end(b), " dB");
    break;
  case ST_LIMITER: put(b, s->limiter == LIM_OFF ? L("off", "aus") : LIM[s->limiter]); break;
  case ST_USB: put(b, USB[s->lang][s->usb_out]); break;
  case ST_PC:
  case ST_RESET: put(b, app.confirm ? L("SEL = yes", "SEL = ja") : "SEL 2x"); break;
  default: put(b, ">"); break;
  }
}
static void draw_settings(void) {
  int c = app.cursor[SCR_SETTINGS], top = list_top(c, ST_COUNT), s_lang = app.s.lang;
  char v[20];
  draw_header(); /* (the cursor's number is up there) */
  for (int r = 0; r < LIST_ROWS; r++) {
    int i = top + r, sw = setting_switch(i);
    if (sw >= 0) {
      list_row(r, i == c, ST_LABEL[s_lang][i], C_TXT, 0, 0);
      list_toggle(r, sw);
    } else {
      setting_value(i, v);
      list_row(r, i == c, ST_LABEL[s_lang][i], C_TXT, v, i == ST_BT ? C_WARN : C_ACC);
    }
  }
  list_scroll(top, ST_COUNT);
}

static void info_line(int r, const char *k, const char *v, uint16_t vc) {
  txt(8, 26 + r * 18, k, C_DIM);
  txt(112, 26 + r * 18, v, vc);
}
static void draw_info(void) {
  char b[40], *p;
  audio_stats_t as;
  uint32_t t = millis() / 1000, n = aload.us_n, load = (n ? aload.us_sum / n : 0) * 100u / 2902u, bad;
  audio_stats(&as);
  area(HDR_H, FOOT_Y);
  info_line(0, "Firmware", APP_NAME " " APP_VER, C_TXT);
  p = put_uint(b, t / 3600);
  p = put(p, "h ");
  p = put_uint(p, t / 60 % 60);
  p = put(p, "m ");
  p = put_uint(p, t % 60);
  put(p, "s");
  info_line(1, L("Uptime", "Laufzeit"), b, C_TXT);
  p = put_uint(b, load); /* DSP time per block against its budget (2902 us at 128 frames; the emulator's blocks are 256) */
  put(p, " %");
  info_line(2, L("DSP load", "DSP-Last"), b, C_TXT);
  load = load > 100 ? 100 : load;
  rect(160, 66, 72, 8, C_LINE);
  rect(160, 66, (int)(load * 72u / 100u), 8, load > 80 ? C_WARN : C_OK);
  p = put_uint(b, aload.us_max);
  p = put(p, " us  ");
  p = put_fixed(p, (int32_t)as.peak_permille, 10, 0);
  put(p, " %");
  info_line(3, L("Peak", "Spitze"), b, C_TXT);
  p = put_uint(b, app.bt_connects);
  p = put(p, L(" conn. ", " verb. "));
  p = put_uint(p, app.bt_drops);
  put(p, L(" lost", " ab"));
  info_line(4, "Bluetooth", b, app.bt_drops ? C_WARN : C_TXT);
  /* Bluetooth as the stack sees it: rc of the last switch-on, features (1 audio, 2 MIDI), ready, state */
  p = put(b, "rc ");
  p = app.bt_rc < 0 ? put(p, "-") : p;
  p = put_uint(p, (uint32_t)(app.bt_rc < 0 ? -app.bt_rc : app.bt_rc));
  p = put(p, " f");
  p = put_uint(p, app.bt_feat);
  p = put(p, " r");
  p = put_uint(p, app.bt_ready);
  p = put(p, " st");
  put_uint(p, (uint32_t)app.bt_state);
  info_line(5, L("BT diag", "BT-Diagnose"), b, C_FAINT);
  bad = aload.bt_missing + as.overruns;
  put_uint(b, bad);
  info_line(6, L("Dropouts", "Aussetzer"), b, bad ? C_WARN : C_OK);
  put_uint(b, app.clips);
  info_line(7, "Clips", b, app.clips ? C_WARN : C_OK);
  p = put_uint(b, battery_raw());
  put(p, L(" (raw)", " (roh)"));
  info_line(8, L("Battery", "Akku"), b, C_TXT);
  int used = 0;
  for (int k = 0; k < USER_SLOTS; k++) {
    used += app.s.user_used[k];
  }
  p = put_uint(b, (uint32_t)used);
  p = put(p, "/16 ");
  put(p, app.save_rc ? L("error", "Fehler") : app.dirty ? L("unsaved", "offen") : L("saved", "gesichert"));
  info_line(9, L("Profiles", "Profile"), b, app.save_rc ? C_BAD : app.dirty ? C_WARN : C_OK);
}

/* ---- USB details: the port as the host of a USB audio interface */
static const char *uh_big(int st) {
  static const char *const W[LANG_COUNT][UH_PC + 1] = {{"OFF", "WAITING", "CONNECTING", "HUB ONLY", "PLAYING", "NO AUDIO", "LOW-SPEED", "COMPUTER"},
                                                       {"AUS", "WARTET", "VERBINDE", "NUR HUB", "SPIELT", "KEIN AUDIO", "LOW-SPEED", "COMPUTER"}};
  return st >= 0 && st <= UH_PC ? W[app.s.lang][st] : "?";
}
static void draw_pairs(int y) { /* the output pair as three big fields: the chosen one and its neighbours */
  static const uint8_t XS[3] = {8, 82, 156}, WS[3] = {68, 68, 76};
  char b[12];
  const usbh_info_t *u = &app.uh;
  if (u->state == UH_RUN && u->ch <= 2) {
    rrect(8, y, 68, 34, 5, C_ACC);
    big(u->ch == 1 ? 10 : 18, y + 1, u->ch == 1 ? "MONO" : "1/2", C_BG);
    txt(84, y + 9, L("only one pair", "nur ein Paar"), C_DIM);
    return;
  }
  int n = usb_pairs(), pair = usb_cur_pair(), cur = pair == (int)USB_PAIR_ALL || pair > n ? n : pair, first = cur - 1;
  first = first > n - 2 ? n - 2 : first;
  first = first < 0 ? 0 : first;
  for (int k = 0; k < 3 && first + k <= n; k++) {
    int o = first + k, x = XS[k], w = WS[k], len;
    put_pair(b, o == n ? (int)USB_PAIR_ALL : o);
    len = txt_w(b) / 8;
    if (o == cur) {
      rrect(x, y, w, 34, 5, C_ACC);
    } else {
      rframe(x, y, w, 34, 5, C_LINE, C_CARD);
    }
    if (len <= 4) {
      big(x + w / 2 - len * 8, y + 1, b, o == cur ? C_BG : C_DIM);
    } else {
      txt_c(x + w / 2, y + 9, b, o == cur ? C_BG : C_DIM);
    }
  }
}
static void usb_chain(int hubs, int last) { /* FM-1, the hub chips, and what comes after: 1 searching, 2 failed */
  int n = 1 + hubs + (last ? 1 : 0), pitch = n > 5 ? 38 : 46;
  uint16_t lc = last == 2 ? C_BAD : C_WARN;
  char b[3] = "H1";
  for (int i = 0; i < n; i++) {
    int x = 8 + i * pitch, end = last && i == n - 1;
    uint16_t c = i == 0 ? C_ACC : end ? lc : C_OK;
    rframe(x, 104, 30, 22, 4, c, C_CARD);
    b[1] = (char)('0' + i);
    txt_c(x + 15, 107, i == 0 ? "FM" : end ? (last == 2 ? "?" : "..") : b, c);
    if (i < n - 1) {
      rect(x + 30, 114, pitch - 30, 2, last && i == n - 2 ? lc : C_OK);
    }
  }
}
static void usb_out_line(void) { /* "Output" and the pair, small */
  char b[12];
  txt(8, 174, L("Output", "Ausgang"), C_DIM);
  put_pair(b, app.s.usb_pair);
  txt_r(232, 174, b, C_ACC);
}
static void draw_usb(void) {
  char b[48], *p;
  const usbh_info_t *u = &app.uh;
  int st = u->state;
  area(HDR_H, FOOT_Y);
  big(8, 26, uh_big(st), st == UH_RUN ? C_OK : st == UH_OFF ? C_DIM : st == UH_WAIT || st == UH_ENUM || st == UH_HUB ? C_WARN : C_BAD);
  if (st == UH_OFF || st == UH_PC) { /* how to: three steps */
    static const char *const STEP[LANG_COUNT][3] = {{"Unplug the computer", "Powered hub + card", "Press SEL"},
                                                    {"Computer abziehen", "Hub mit Netzteil + Karte", "SEL drücken"}};
    txt_r(232, 34, L("USB host", "USB-Host"), C_FAINT);
    for (int i = 0; i < 3; i++) {
      uint16_t c = st == UH_PC && i == 0 ? C_BAD : C_ACC;
      b[0] = (char)('1' + i), b[1] = 0;
      rframe(8, 65 + i * 24, 18, 18, 9, c, C_BG);
      txt_c(17, 66 + i * 24, b, c);
      txt(34, 66 + i * 24, STEP[app.s.lang][i], st == UH_PC && i ? C_DIM : C_TXT);
    }
    txt(8, 142, L("The FM-1 gives no 5 V.", "Der FM-1 liefert keine 5 V."), C_FAINT);
    rect(8, 166, 224, 1, C_LINE);
    usb_out_line();
    txt(8, 194, L("Back to the PC: REC 2x", "Zurück zum PC: REC 2x"), C_FAINT);
    return;
  }
  if (st != UH_RUN) { /* searching, or where it stopped: to read out */
    static const char *const WHY[LANG_COUNT][UH_PC + 1] = {
        {"", "Plug in a sound card / hub", "Setting the device up", "Plug the card into the hub", "", "has no audio output", "device too slow (1.5 M)", ""},
        {"", "Soundkarte / Hub anstecken", "Gerät wird eingerichtet", "Karte am Hub anstecken", "", "hat keinen Audio-Ausgang", "Gerät zu langsam (1,5 M)", ""}};
    static const char *const UD[LANG_COUNT][UD_DEEP + 1] = {
        {"", "port reset", "port off", "no answer", "address", "descriptor", "low speed", "no audio output", "configuration", "format refused", "too many hubs"},
        {"", "Port-Reset", "Port aus", "keine Antwort", "Adresse", "Beschreibung", "Low-Speed", "kein Audio-Ausgang", "Konfiguration", "Format abgelehnt", "zu viele Hubs"}};
    const int lg = app.s.lang;
    static const char HEX[] = "0123456789ABCDEF";
    int fail = st == UH_NOAUDIO || st == UH_LOWSPEED || u->diag, id = u->vid || u->pid;
    if (id) {
      p = put(b, L("Device ", "Gerät "));
      for (int k = 12; k >= 0; k -= 4) {
        *p++ = HEX[(u->vid >> k) & 15];
      }
      *p++ = ':';
      for (int k = 12; k >= 0; k -= 4) {
        *p++ = HEX[(u->pid >> k) & 15];
      }
      *p = 0;
      txt(8, 60, b, C_TXT);
    } else if (u->name[0]) {
      txt(8, 60, u->name, C_TXT);
    }
    if (u->diag) {
      txt(8, 76, u->diag <= UD_DEEP ? UD[lg][u->diag] : "?", C_WARN);
    } else {
      txt(8, id || u->name[0] ? 76 : 60, WHY[lg][st], C_DIM);
    }
    usb_chain(u->hubs > 4 ? 4 : u->hubs, fail ? 2 : 1);
    if (u->diag) {
      p = put(b, L("Stopped: level ", "Stopp: Ebene "));
      p = put_uint(p, u->diag_depth);
      p = put(p, ", Port ");
      put_uint(p, u->diag_port);
      txt(8, 134, b, C_DIM);
    } else if (u->hubs) {
      p = put_uint(b, u->hubs);
      put(p, u->hubs == 1 ? L(" hub chip found", " Hub-Chip gefunden") : L(" hub chips found", " Hub-Chips gefunden"));
      txt(8, 134, b, C_DIM);
    }
    rect(8, 158, 224, 1, C_LINE);
    if (st == UH_NOAUDIO || st == UH_LOWSPEED) {
      txt(8, 164, L("Tip: plug the card straight", "Tipp: Karte direkt an den"), C_FAINT);
      txt(8, 180, L("into the first hub.", "ersten Hub stecken."), C_FAINT);
      txt(8, 198, L("Full speed only, max. 4 hubs", "Nur Full-Speed, max. 4 Hubs"), C_FAINT);
    } else {
      usb_out_line();
    }
    return;
  }
  static const char *const SY[LANG_COUNT][4] = {{"", "async", "adaptive", "sync"}, {"", "asynchron", "adaptiv", "synchron"}};
  p = put(b, "UAC");
  put_uint(p, u->uac);
  txt_r(232, 34, b, C_DIM);
  txt(8, 60, u->name[0] ? u->name : "USB-Audio", C_TXT);
  p = put_uint(b, u->rate / 1000);
  if (u->rate % 1000) {
    p = put(p, L(".", ","));
    p = put_uint(p, u->rate / 100 % 10);
  }
  p = put(p, " kHz  ");
  p = put_uint(p, u->bits);
  p = put(p, " Bit  ");
  put(p, SY[app.s.lang][u->sync & 3]);
  txt(8, 76, b, C_DIM);
  txt(8, 98, L("Output", "Ausgang"), C_DIM);
  if (u->ch > 2) {
    p = put(b, L("of ", "von "));
    p = put_uint(p, u->ch);
    put(p, L(" channels", " Kanälen"));
    txt_r(232, 98, b, C_FAINT);
  }
  draw_pairs(116);
  /* the health of the stream: what to read out when something is wrong */
  uint32_t f = u->target ? (uint32_t)u->fill * 80u / u->target : 0, lost = u->under + u->over;
  f = f > 160 ? 160 : f;
  txt(8, 158, L("Buffer", "Puffer"), C_DIM);
  rect(72, 162, 160, 8, C_LINE);
  rect(72, 162, (int)f, 8, f < 20 || f > 140 ? C_WARN : C_OK);
  rect(152, 160, 1, 12, C_TXT);
  p = put(b, L("Clock ", "Takt "));
  p = put(p, u->ppm < 0 ? "-" : "+");
  p = put_uint(p, (uint32_t)(u->ppm < 0 ? -u->ppm : u->ppm));
  put(p, " ppm");
  txt(8, 176, b, C_DIM);
  p = put(b, L("Dropouts ", "Aussetzer "));
  put_uint(p, lost);
  txt_r(232, 176, b, lost > 2 ? C_WARN : C_OK);
  p = put_uint(b, u->pkts);
  p = put(p, L(" pkt  ", " Pak.  "));
  p = put_uint(p, u->hubs);
  p = put(p, L(" hubs  V", " Hubs  V"));
  p = put_uint(p, u->variant);
  if (u->feedback) {
    p = put(p, " FB");
    put_uint(p, u->fbn);
  }
  b[28] = 0;
  txt(8, 194, b, C_FAINT);
}

static void usb_input(int sel, int alg) {
  int d = encoder(ENC_KNOB1) + sel + alg + button_pressed(BTN_OCT_UP) - button_pressed(BTN_OCT_DOWN);
  if (d) {
    usb_output_step(d);
  }
  if (button_pressed(BTN_SEL)) {
    if (app.uh.state == UH_OFF || app.uh.state == UH_PC) {
      usbh_enable(1);
      app_toast(L("USB host on", "USB-Host an"));
    } else {
      usbh_reconnect();
      app_toast(L("Reconnecting", "Neu verbinden"));
    }
    app.uh_at = 0;
    body = 1;
  }
  if (button_pressed(BTN_REC)) {
    if (app.confirm) {
      if (app.dirty) {
        app_save_now();
      }
      usbh_reboot();
    } else {
      app.confirm = 1;
      app_toast(L("REC again: restart", "Nochmal REC: Neustart"));
    }
  }
}

static void draw_body(void) {
  switch (app.screen) {
  case SCR_MAIN: draw_home(); draw_meters(); break;
  case SCR_EQ: draw_graph(); draw_band(); break;
  case SCR_PROFILES: draw_profiles(); break;
  case SCR_SETTINGS: draw_settings(); break;
  case SCR_USB: draw_usb(); break;
  default: draw_info(); break;
  }
}

/* ---- input */
static void go(int scr) {
  app.screen = scr;
  app.confirm = 0;
  full = 1;
}
static void edit_band(int k, int what, int det) {
  eq_band_t *b = &app.s.work.band[k];
  int n = det < 0 ? -det : det, dir = det < 0 ? -1 : 1, xf = 0;
  n = n >= 3 ? n * 4 : n; /* a fast turn goes further */
  for (int i = 0; i < n; i++) {
    if (what == 0) {
      unsigned st = b->freq * 3u / 100u;
      st = st ? st : 1;
      b->freq = (uint16_t)(dir > 0 ? b->freq + st : (b->freq > st ? b->freq - st : 1));
    } else if (what == 1) {
      b->gain2 = (int8_t)(b->gain2 + dir);
    } else if (what == 2) {
      unsigned st = b->q100 * 6u / 100u;
      st = st ? st : 1;
      b->q100 = (uint16_t)(dir > 0 ? b->q100 + st : (b->q100 > st ? b->q100 - st : 1));
    }
    eq_band_sanitize(b);
  }
  if (what == 3) { /* the type: a different filter, cross-fade */
    b->type = (uint8_t)((b->type + EQ_TYPES + (det > 0 ? 1 : -1)) % EQ_TYPES);
    eq_band_sanitize(b);
    xf = 1;
  }
  if (what == 4) {
    b->on ^= 1;
    xf = 1;
  }
  app.s.modified = 1;
  app_apply(xf);
  app_changed();
  body = 1;
}
static void setting_change(int i, int det) {
  settings_t *s = &app.s;
  int on = det > 0;
  switch (i) {
  case ST_LANG:
    s->lang = (uint8_t)((s->lang + LANG_COUNT + (det > 0 ? 1 : -1)) % LANG_COUNT);
    full = 1; /* every text on the screen */
    break;
  case ST_BT: app_bt_set(on); break;
  case ST_BTAUTO: s->bt_auto = (uint8_t)on; break;
  case ST_SOURCE: s->source = (uint8_t)((s->source + SRC_COUNT + (det > 0 ? 1 : -1)) % SRC_COUNT); break;
  case ST_IN: s->in_gain2 = (int8_t)(s->in_gain2 + det); break;
  case ST_OUT: s->out_gain2 = (int8_t)(s->out_gain2 + det); break;
  case ST_HEADROOM: s->auto_headroom = (uint8_t)on; break;
  case ST_LIMITER: s->limiter = (uint8_t)((s->limiter + LIM_COUNT + (det > 0 ? 1 : -1)) % LIM_COUNT); break;
  case ST_EQ: s->eq_on = (uint8_t)on; break;
  case ST_USB: s->usb_out = (uint8_t)((s->usb_out + 3 + (det > 0 ? 1 : -1)) % 3); break;
  case ST_AUTOSAVE: s->autosave = (uint8_t)on; break;
  default: return;
  }
  s->in_gain2 = s->in_gain2 < -24 ? -24 : s->in_gain2 > 24 ? 24
                                                          : s->in_gain2;
  s->out_gain2 = s->out_gain2 < -48 ? -48 : s->out_gain2 > 12 ? 12
                                                              : s->out_gain2;
  app_apply(i == ST_EQ);
  app_changed();
  body = 1;
}
static void setting_select(int i) {
  switch (i) {
  case ST_BT: setting_change(i, app.s.bt_on && !app.bt_hold ? -1 : 1); return;
  case ST_BTAUTO: setting_change(i, app.s.bt_auto ? -1 : 1); return;
  case ST_HEADROOM: setting_change(i, app.s.auto_headroom ? -1 : 1); return;
  case ST_EQ: setting_change(i, app.s.eq_on ? -1 : 1); return;
  case ST_AUTOSAVE: setting_change(i, app.s.autosave ? -1 : 1); return;
  case ST_LANG:
  case ST_SOURCE:
  case ST_LIMITER:
  case ST_USB: setting_change(i, 1); return;
  case ST_BTRESTART: app_bt_restart(); break;
  case ST_SAVE:
    app_save_now();
    app_toast(app.save_rc == 0 ? L("Saved", "Gespeichert") : L("Saving failed", "Speichern fehlgeschlagen"));
    break;
  case ST_RESET:
    if (app.confirm) {
      app.confirm = 0;
      app_factory_reset();
    } else {
      app.confirm = 1;
      app_toast(L("SEL again: reset all", "Nochmal SEL: zurücksetzen"));
    }
    break;
  case ST_INFO: go(SCR_INFO); return;
  case ST_USBHOST: go(SCR_USB); return;
  case ST_PC: /* the port back to the computer: a restart */
    if (app.confirm) {
      if (app.dirty) {
        app_save_now();
      }
      usbh_reboot();
      app.confirm = 0;
    } else {
      app.confirm = 1;
      app_toast(L("SEL again: restart", "Nochmal SEL: Neustart"));
    }
    break;
  }
  body = 1;
}
static int step_profile(int from, int dir) {
  for (int i = 1; i <= PROFILE_COUNT; i++) {
    int p = (from + dir * i + PROFILE_COUNT * 2) % PROFILE_COUNT;
    if (profile_valid(p)) {
      return p;
    }
  }
  return from;
}

void ui_input(void) {
  static uint32_t confirm_at;
  static int confirm_was;
  int scr = app.screen;
  if (app.confirm && !confirm_was) {
    confirm_at = millis();
  }
  confirm_was = app.confirm;
  if (app.confirm && millis() - confirm_at > 4000u) { /* the second press has to come soon: no restart by a stray key later */
    app.confirm = 0;
    body = 1;
  }
  if (button_pressed(BTN_HOME)) {
    go(SCR_MAIN);
  }
  if (button_pressed(BTN_EDIT)) {
    go(SCR_EQ);
  }
  if (button_pressed(BTN_FX)) {
    app.cursor[SCR_PROFILES] = app.s.profile;
    go(SCR_PROFILES);
  }
  if (button_pressed(BTN_GLO)) {
    go(scr == SCR_SETTINGS ? SCR_USB : scr == SCR_USB ? SCR_INFO : SCR_SETTINGS);
  }
  if (button_pressed(BTN_PLAY)) {
    app.s.bypass ^= 1;
    app_apply(1);
    app_changed();
    app_toast(app.s.bypass ? L("Bypass: unprocessed", "Bypass: unbearbeitet") : L("DSP on", "DSP an"));
    full = 1;
  }
  if (scr != SCR_USB && button_pressed(BTN_REC)) {
    aload.us_max = 0, aload.us_sum = 0, aload.us_n = 0, aload.bt_missing = 0;
    app.clips = 0, app.bt_drops = 0, app.bt_connects = app.bt_state >= BTS_CONNECTED;
    dsp.lim_min = Q28_ONE;
    app_toast(L("Counters reset", "Zähler zurückgesetzt"));
  }
  int pr = encoder(ENC_PRESETS);
  if (pr) {
    app_load_profile(step_profile(app.s.profile, pr > 0 ? 1 : -1));
    app.cursor[SCR_PROFILES] = app.s.profile;
    body = 1;
  }
  scr = app.screen;
  if (scr == SCR_MAIN) {
    home_input();
  }
  int sel = encoder(ENC_SELECT), alg = encoder(ENC_ALGORITHM);
  if (scr == SCR_USB) {
    usb_input(sel, alg);
  } else if (scr == SCR_EQ) {
    int k = app.s.sel_band, mv = sel + alg + button_pressed(BTN_OCT_UP) - button_pressed(BTN_OCT_DOWN);
    if (mv) {
      k = (k + EQ_BANDS * 4 + (mv > 0 ? 1 : -1)) % EQ_BANDS;
      app.s.sel_band = (uint8_t)k;
      body = 1;
    }
    for (int e = 0; e < 4; e++) {
      int d = encoder(ENC_KNOB1 + e);
      if (d) {
        edit_band(k, e, d);
      }
    }
    if (button_pressed(BTN_SEL)) {
      edit_band(k, 4, 0);
    }
    for (int kk = 0; kk < EQ_BANDS; kk++) {
      if (key_pressed(kk)) {
        app.s.sel_band = (uint8_t)kk;
        edit_band(kk, 4, 0);
      }
    }
  } else if (scr == SCR_PROFILES) {
    int *c = &app.cursor[SCR_PROFILES];
    int mv = sel + alg + button_pressed(BTN_OCT_UP) - button_pressed(BTN_OCT_DOWN);
    if (mv) {
      *c = (*c + PROFILE_COUNT * 4 + mv) % PROFILE_COUNT;
      body = 1;
    }
    if (button_pressed(BTN_SEL)) {
      app_load_profile(*c);
      body = 1;
    }
    if (button_pressed(BTN_SAVE)) {
      app_store_profile(*c);
      body = 1;
    }
  } else if (scr == SCR_SETTINGS) {
    int *c = &app.cursor[SCR_SETTINGS];
    int mv = sel + button_pressed(BTN_OCT_UP) - button_pressed(BTN_OCT_DOWN);
    if (mv) {
      *c = (*c + ST_COUNT * 4 + mv) % ST_COUNT;
      app.confirm = 0;
      body = 1;
    }
    int d = encoder(ENC_KNOB1) + alg;
    if (d) {
      setting_change(*c, d);
    }
    if (button_pressed(BTN_SEL)) {
      setting_select(*c);
    }
  }
  if (button_pressed(BTN_SAVE) && scr != SCR_PROFILES) {
    app_save_now();
    app_toast(app.save_rc == 0 ? L("All saved", "Alles gespeichert") : L("Saving failed", "Speichern fehlgeschlagen"));
  }
  /* LEDs: PLAY = the DSP works, the screen's button, keys 1..5 = the bands that are on */
  led_button(BTN_PLAY, !app.s.bypass);
  led_button(BTN_HOME, app.screen == SCR_MAIN);
  led_button(BTN_EDIT, app.screen == SCR_EQ);
  led_button(BTN_FX, app.screen == SCR_PROFILES);
  led_button(BTN_GLO, app.screen >= SCR_SETTINGS);
  for (int k = 0; k < EQ_BANDS; k++) {
    led_key(k, app.s.work.band[k].on);
  }
}

/* ---- drawing */
void ui_init(void) { full = 1; }
void ui_redraw(void) { full = 1; }
void ui_curve_changed(void) { body = 1; }

static void meters_update(void) {
  int32_t in = db10_of_q23(dsp.peak_in), out = db10_of_q23(dsp.peak_out);
  uint32_t lm = dsp.lim_min, cl = dsp.clips;
  static uint32_t clips_seen;
  dsp.peak_in = 0, dsp.peak_out = 0, dsp.lim_min = Q28_ONE; /* (a race with audio() loses one granule's peak at most) */
  app.m_in[0] = in > app.m_in[0] - 15 ? in : app.m_in[0] - 15; /* falls 1.5 dB a frame */
  app.m_out[0] = out > app.m_out[0] - 15 ? out : app.m_out[0] - 15;
  int32_t gr = db10_of_q23(lm >> 5);
  app.gr10 = gr < app.gr10 ? gr : (app.gr10 + 5 < 0 ? app.gr10 + 5 : 0);
  if (cl != clips_seen) {
    app.clips += cl - clips_seen;
    clips_seen = cl;
    app.clip_until = millis() + 1500;
  }
}

void ui_draw(void) {
  uint32_t now = millis();
  int key = app.bt_state | app.bt_hold << 3 | app.s.bypass << 4 | app.s.eq_on << 5 | app.screen << 6 | app.uh.state << 10 | app.s.usb_pair << 14;
  if (now - meter_at >= 80) {
    meter_at = now;
    meters_update();
    if (app.screen == SCR_MAIN && !full) {
      draw_meters();
    }
  }
  if (full) {
    clear(C_BG);
    draw_header();
    draw_body();
    draw_footer();
    full = body = 0;
    status_key = key;
    body_at = now;
    return;
  }
  if (key != status_key) {
    status_key = key;
    draw_header();
    draw_footer(); /* (its keys depend on the state) */
    if (app.screen == SCR_MAIN) {
      body = 1;
    }
  }
  if (toast_drawn != app.toast_until || (toast_shown && (int32_t)(app.toast_until - now) <= 0)) {
    draw_footer();
  }
  if (body && now - body_at >= 60) { /* at most ~16 a second */
    body = 0;
    body_at = now;
    draw_body();
  }
  if ((app.screen == SCR_INFO || app.screen == SCR_USB) && now - info_at >= (app.screen == SCR_USB ? 500u : 1000u)) {
    info_at = now;
    if (app.screen == SCR_USB) {
      draw_usb();
    } else {
      draw_info();
    }
  }
}
