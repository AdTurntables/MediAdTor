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

#define C_BG RGB(6, 8, 12)
#define C_BAR RGB(22, 26, 34)
#define C_SEL RGB(34, 52, 74)
#define C_GRID RGB(32, 38, 48)
#define C_GRID0 RGB(76, 86, 100)
#define C_DIM RGB(120, 128, 140)
#define C_TXT WHITE
#define C_ACC RGB(0, 190, 255)
#define C_OK RGB(60, 220, 120)
#define C_WARN RGB(255, 190, 0)
#define C_BAD RGB(255, 70, 60)
static const uint16_t BAND_COL[EQ_BANDS] = {RGB(255, 110, 80), RGB(255, 200, 60), RGB(110, 230, 110), RGB(70, 190, 255), RGB(200, 120, 255)};

#define HDR_H 20
#define FOOT_Y 222
#define ROW_H 16
#define LIST_Y 24
#define LIST_ROWS 12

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

static void txt(int x, int y, const char *s, uint16_t c) { text(x, y, s, c, FONT_SMALL); }
static void txt_r(int xr, int y, const char *s, uint16_t c) { text(xr - text_width(s, FONT_SMALL), y, s, c, FONT_SMALL); }
static void area(int y0, int y1) { rect(0, y0, SCREEN_W, y1 - y0, C_BG); }

/* ---- header and footer */
static const char *const SCREEN_NAME[SCR_COUNT] = {"BT-USB BRUECKE", "EQUALIZER", "PROFILE", "EINSTELLUNGEN", "USB-SOUNDKARTE", "SYSTEM"};
static const char *bt_word(int st) {
  static const char *const W[] = {"BT AUS", "STARTET", "WARTET", "VERBUNDEN", "SPIELT"};
  return W[st];
}
static uint16_t bt_col(int st) {
  static const uint16_t C[] = {C_DIM, C_WARN, C_ACC, C_OK, C_OK};
  return C[st];
}
static void draw_header(void) {
  rect(0, 0, SCREEN_W, HDR_H, C_BAR);
  txt(6, 2, SCREEN_NAME[app.screen], C_TXT);
  int x = SCREEN_W - 6;
  if (app.s.bypass) {
    txt_r(x, 2, "BYP", C_BAD);
    x -= 32;
  } else if (!app.s.eq_on) {
    txt_r(x, 2, "EQ-", C_WARN);
    x -= 32;
  }
  txt_r(x, 2, bt_word(app.bt_state), bt_col(app.bt_state));
  if (app.uh.state != UH_OFF && app.uh.state != UH_PC) {
    txt(150, 2, "USB", app.uh.state == UH_RUN ? C_OK : C_WARN);
  }
}
static const char *const HINT[SCR_COUNT] = {
    "EDIT:EQ  FX:PROFIL  GLO:SETUP", "K1 F  K2 G  K3 Q  K4 TYP  SEL", "SEL LADEN   SAVE SPEICHERN",
    "SEL WAEHLEN   K1 WERT", "SEL AN/NEU   REC 2x NEUSTART", "REC NULLEN   GLO ZURUECK"};
static void draw_footer(void) {
  rect(0, FOOT_Y, SCREEN_W, SCREEN_H - FOOT_Y, C_BAR);
  toast_shown = (int32_t)(app.toast_until - millis()) > 0;
  toast_drawn = app.toast_until;
  if (toast_shown) {
    txt((SCREEN_W - text_width(app.toast, FONT_SMALL)) / 2, FOOT_Y + 1, app.toast, C_ACC);
  } else {
    txt(4, FOOT_Y + 1, HINT[app.screen], C_DIM);
  }
}

/* ---- HOME */
static int meter_x(int32_t d10) { /* -48 .. 0 dB over 192 px */
  d10 = d10 < -480 ? -480 : d10 > 0 ? 0
                                    : d10;
  return (int)((d10 + 480) * 2 / 5);
}
static void bar(int y, int32_t d10) {
  int n = meter_x(d10), g = meter_x(-60), w = meter_x(-10);
  rect(44, y, 192, 8, C_GRID);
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
  area(158, 214);
  txt(4, 158, "IN", C_DIM);
  bar(162, app.m_in[0]);
  txt(4, 176, "OUT", C_DIM);
  bar(180, app.m_out[0]);
  p = put(b, "GR ");
  fmt_db10(p, app.gr10);
  txt(4, 196, b, app.gr10 < -5 ? C_WARN : C_DIM);
  if ((int32_t)(app.clip_until - millis()) > 0) {
    txt(96, 196, "CLIP", C_BAD);
  }
  p = put(b, "VOL ");
  p = put_uint(p, master_knob() * 100u / 1023u);
  put(p, "%");
  txt_r(236, 196, b, C_DIM);
}
static void draw_home(void) {
  char b[40], nm[12], *p;
  area(HDR_H, 158);
  int st = app.bt_state;
  text(8, 26, bt_word(st), bt_col(st), FONT_BIG);
  if (st == BTS_OFF) {
    txt(8, 60, "Bluetooth aus: GLO > Bluetooth", C_DIM);
  } else if (st == BTS_STARTING) {
    txt(8, 60, "Funk startet ...", C_DIM);
  } else if (st == BTS_WAITING) {
    txt(8, 60, "Koppeln: am Handy suchen nach", C_DIM);
    txt(8, 76, "\"FM1 Community\" (SDK-Name)", C_ACC);
  } else {
    txt(8, 60, st == BTS_PLAYING ? "Audio laeuft" : "Verbunden, keine Wiedergabe", C_TXT);
    txt(8, 76, "SBC 44.1kHz 16bit Stereo", C_DIM);
  }
  txt(8, 96, "PROFIL", C_DIM);
  profile_name(app.s.profile, nm);
  p = put(b, nm);
  if (app.s.modified) {
    put(p, "*");
  }
  text(8, 112, b, app.s.bypass ? C_DIM : C_ACC, FONT_BIG);
  p = put(b, app.s.bypass ? "BYPASS" : app.s.eq_on ? "EQ AN" : "EQ AUS");
  if (!app.s.bypass && app.headroom2) {
    p = put(p, "  HR ");
    fmt_db2(p, -app.headroom2);
    while (*p) {
      p++;
    }
  }
  if (!app.s.bypass) {
    static const char *const L[LIM_COUNT] = {"  LIM AUS", "  LIM 0.0", "  LIM -0.5", "  LIM -1.0", "  LIM -3.0"};
    put(p, L[app.s.limiter]);
  }
  txt(8, 142, b, C_DIM);
}

/* ---- EQ */
#define G_Y0 22
#define G_H 120
#define G_MID (G_Y0 + G_H / 2)
static int freq_x(unsigned f) { /* log 20 Hz .. 20 kHz over 0..238 */
  int32_t l = (int32_t)ilog2_q16(f) - 283242; /* log2(f / 20), Q16 */
  return (int)(l * 238 / 653118);             /* / log2(1000) (32-bit: l * 238 < 2^28) */
}
static int db10_y(int32_t d10) {
  int y = G_MID - (int)(d10 * 2 / 5); /* 4 px per dB */
  return y < G_Y0 ? G_Y0 : y > G_Y0 + G_H - 1 ? G_Y0 + G_H - 1
                                              : y;
}
static void draw_graph(void) {
  static const uint16_t FG[] = {50, 100, 200, 500, 1000, 2000, 5000, 10000};
  rect(0, G_Y0, SCREEN_W, G_H, C_BG);
  for (unsigned i = 0; i < sizeof FG / sizeof FG[0]; i++) {
    int x = freq_x(FG[i]);
    rect(x, G_Y0, 1, G_H, C_GRID);
  }
  for (int d = -12; d <= 12; d += 6) {
    rect(0, db10_y(d * 10), SCREEN_W, 1, d ? C_GRID : C_GRID0);
  }
  txt(freq_x(100) + 2, G_Y0 + G_H - 16, "100", C_GRID0);
  txt(freq_x(1000) + 2, G_Y0 + G_H - 16, "1K", C_GRID0);
  txt(freq_x(10000) + 2, G_Y0 + G_H - 16, "10K", C_GRID0);
  txt(2, db10_y(120) - 1, "+12", C_GRID0);
  txt(2, db10_y(-120) - 15, "-12", C_GRID0);
  uint16_t cc = app.s.bypass || !app.s.eq_on ? C_DIM : C_ACC;
  for (int i = 1; i < CURVE_POINTS; i++) {
    int x0 = (i - 1) * 2, x1 = i * 2, y0 = db10_y(app.curve[i - 1]), y1 = db10_y(app.curve[i]);
    line(x0, y0, x1, y1, cc);
    line(x0, y0 + 1, x1, y1 + 1, cc); /* two pixels thick */
  }
  for (int k = 0; k < EQ_BANDS; k++) {
    const eq_band_t *b = &app.s.work.band[k];
    int x = freq_x(b->freq), y = b->type >= EQ_HPF ? G_MID : db10_y(b->gain2 * 5);
    x = x < 4 ? 4 : x > 235 ? 235
                             : x;
    if (b->on) {
      rect(x - 3, y - 3, 7, 7, BAND_COL[k]);
    } else {
      frame(x - 3, y - 3, 7, 7, BAND_COL[k]);
    }
    if (k == app.s.sel_band) {
      frame(x - 5, y - 5, 11, 11, C_TXT);
    }
  }
}
static void draw_band(void) {
  char b[24], *p;
  int k = app.s.sel_band;
  const eq_band_t *bd = &app.s.work.band[k];
  area(G_Y0 + G_H, FOOT_Y);
  rect(4, 148, 10, 10, BAND_COL[k]);
  p = put_uint(b, (uint32_t)k + 1);
  p = put(p, " ");
  put(p, BAND_NAME[k]);
  txt(20, 145, b, C_TXT);
  txt_r(200, 145, TYPE_NAME[bd->type], C_DIM);
  txt_r(236, 145, bd->on ? "AN" : "AUS", bd->on ? C_OK : C_BAD);
  txt(4, 164, "FREQ K1", C_DIM);
  txt(72, 164, "GAIN K2", C_DIM);
  txt(168, 164, "Q K3", C_DIM);
  uint16_t vc = bd->on ? C_TXT : C_DIM;
  fmt_hz(b, bd->freq);
  text(4, 182, b, vc, FONT_BIG);
  if (bd->type >= EQ_HPF) {
    text(72, 182, "--", C_DIM, FONT_BIG);
  } else {
    fmt_db2(b, bd->gain2);
    text(72, 182, b, vc, FONT_BIG);
  }
  fmt_q(b, bd->q100);
  text(168, 182, b, vc, FONT_BIG);
}

/* ---- lists */
static void list_row(int r, int sel, const char *left, uint16_t lc, const char *right, uint16_t rc) {
  int y = LIST_Y + r * ROW_H;
  rect(0, y, SCREEN_W, ROW_H, sel ? C_SEL : C_BG);
  txt(6, y, left, lc);
  if (right) {
    txt_r(234, y, right, rc);
  }
}
static int list_top(int cursor, int n) {
  int top = cursor - LIST_ROWS / 2;
  top = top > n - LIST_ROWS ? n - LIST_ROWS : top;
  return top < 0 ? 0 : top;
}
static void draw_profiles(void) {
  int c = app.cursor[SCR_PROFILES], top = list_top(c, PROFILE_COUNT);
  char nm[16], *p;
  for (int r = 0; r < LIST_ROWS; r++) {
    int i = top + r;
    if (i >= PROFILE_COUNT) {
      list_row(r, 0, "", C_BG, 0, 0);
      continue;
    }
    nm[0] = i == app.s.profile ? '>' : ' ', nm[1] = ' ';
    profile_name(i, nm + 2);
    p = nm;
    while (*p) {
      p++;
    }
    if (i == app.s.profile && app.s.modified) {
      put(p, "*");
    }
    const char *tag = i < FACTORY_COUNT ? "WERK" : profile_valid(i) ? 0
                                                                     : "(leer)";
    list_row(r, i == c, nm, profile_valid(i) ? (i == app.s.profile ? C_ACC : C_TXT) : C_DIM, tag, C_DIM);
  }
}

enum { ST_BT, ST_BTRESTART, ST_USBHOST, ST_SOURCE, ST_IN, ST_OUT, ST_HEADROOM, ST_LIMITER, ST_EQ, ST_USB, ST_AUTOSAVE, ST_SAVE, ST_RESET, ST_INFO, ST_COUNT };
static const char *const ST_LABEL[ST_COUNT] = {"Bluetooth",    "BT neu starten", "USB-Soundkarte", "Quelle",         "Eingangsgain",   "Ausgangsgain",
                                               "Auto-Headroom", "Limiter",        "Equalizer",      "USB-Ausgang",   "Auto-Speichern",
                                               "Jetzt speichern", "Werkseinstell.", "Systeminfo"};
static void setting_value(int i, char *b) {
  static const char *const SRC[SRC_COUNT] = {"BT", "USB", "BT+USB"};
  static const char *const LIM[LIM_COUNT] = {"AUS", "0.0 dBFS", "-0.5 dBFS", "-1.0 dBFS", "-3.0 dBFS"};
  static const char *const USB[3] = {"FEST", "NACH MASTER", "AUS"};
  const settings_t *s = &app.s;
  b[0] = 0;
  switch (i) {
  case ST_BT: put(b, s->bt_on ? "AN" : "AUS"); break;
  case ST_SOURCE: put(b, SRC[s->source]); break;
  case ST_IN:
  case ST_OUT: break;
  case ST_HEADROOM: put(b, s->auto_headroom ? "AN" : "AUS"); break;
  case ST_LIMITER: put(b, LIM[s->limiter]); break;
  case ST_EQ: put(b, s->eq_on ? "AN" : "AUS"); break;
  case ST_USB: put(b, USB[s->usb_out]); break;
  case ST_AUTOSAVE: put(b, s->autosave ? "AN" : "AUS"); break;
  case ST_RESET: put(b, app.confirm ? "SEL = JA" : "[SEL 2x]"); break;
  case ST_USBHOST:
  case ST_BTRESTART:
  case ST_SAVE:
  case ST_INFO: put(b, "[SEL]"); break;
  }
  if (i == ST_IN || i == ST_OUT) {
    char *p = b;
    fmt_db2(p, i == ST_IN ? s->in_gain2 : s->out_gain2);
    while (*p) {
      p++;
    }
    put(p, " dB");
  }
}
static void draw_settings(void) {
  int c = app.cursor[SCR_SETTINGS], top = list_top(c, ST_COUNT);
  char v[20];
  for (int r = 0; r < LIST_ROWS; r++) {
    int i = top + r;
    if (i >= ST_COUNT) {
      list_row(r, 0, "", C_BG, 0, 0);
      continue;
    }
    setting_value(i, v);
    list_row(r, i == c, ST_LABEL[i], C_TXT, v, C_ACC);
  }
}

static void info_line(int y, const char *k, const char *v) {
  txt(6, y, k, C_DIM);
  txt(104, y, v, C_TXT);
}
static void draw_info(void) {
  char b[40], *p;
  audio_stats_t as;
  uint32_t t = millis() / 1000, n = aload.us_n;
  audio_stats(&as);
  area(HDR_H, FOOT_Y);
  info_line(24, "Firmware", APP_NAME " " APP_VER);
#ifdef __wasm__
  info_line(40, "Plattform", "Emulator (Browser)");
#else
  info_line(40, "Plattform", "M-VAVE SDK V14");
#endif
  p = put_uint(b, t / 3600);
  p = put(p, "h ");
  p = put_uint(p, t / 60 % 60);
  p = put(p, "m ");
  p = put_uint(p, t % 60);
  put(p, "s");
  info_line(56, "Laufzeit", b);
  /* Bluetooth as the stack sees it: rc of the last switch-on, features (1 audio, 2 MIDI), ready, connected, playing */
  p = put(b, "rc ");
  p = app.bt_rc < 0 ? put(p, "-") : p;
  p = put_uint(p, (uint32_t)(app.bt_rc < 0 ? -app.bt_rc : app.bt_rc));
  p = put(p, " f");
  p = put_uint(p, app.bt_feat);
  p = put(p, " r");
  p = put_uint(p, app.bt_ready);
  p = put(p, " st");
  put_uint(p, (uint32_t)app.bt_state);
  info_line(72, "BT Diag", b);
  /* DSP time per block (2902 us at 128 frames; the emulator's blocks are 256) */
  p = put_uint(b, n ? aload.us_sum / n : 0);
  p = put(p, " us, max ");
  p = put_uint(p, aload.us_max);
  put(p, " us");
  info_line(88, "DSP/Block", b);
  p = put_fixed(b, (int32_t)as.peak_permille, 10, 0);
  put(p, " % (ISR max)");
#ifdef __wasm__
  info_line(104, "Last", "- (Emulator)");
#else
  info_line(104, "Last", b);
#endif
  p = put_uint(b, as.blocks);
  p = put(p, " / ");
  put_uint(p, as.overruns);
  info_line(120, "Bloecke/Over", b);
  p = put_uint(b, app.bt_connects);
  p = put(p, " / ");
  put_uint(p, app.bt_drops);
  info_line(136, "BT Verb/Abbr", b);
  put_uint(b, aload.bt_missing);
  info_line(152, "BT fehl. Bl.", b);
  p = put_uint(b, app.clips);
  info_line(168, "Clips", b);
  p = put_uint(b, battery_raw());
  put(p, " (ADC roh)");
  info_line(184, "Akku", b);
  int used = 0;
  for (int u = 0; u < USER_SLOTS; u++) {
    used += app.s.user_used[u];
  }
  p = put_uint(b, (uint32_t)used);
  p = put(p, "/16, ");
  put(p, app.save_rc ? "Fehler" : app.dirty ? "ungesp." : "gesp.");
  info_line(200, "Profile", b);
}

/* ---- USB-SOUNDKARTE: the port as the host of a USB audio interface */
static const char *uh_word(int st) {
  static const char *const W[] = {"AUS", "WARTET AUF GERAET", "VERBINDE ...", "HUB: KEINE KARTE", "SPIELT",
                                  "KEIN AUDIO-AUSGANG", "LOW-SPEED: NEIN", "COMPUTER AM USB"};
  return st >= 0 && st <= UH_PC ? W[st] : "?";
}
static void draw_usb(void) {
  char b[40], *p;
  const usbh_info_t *u = &app.uh;
  area(HDR_H, FOOT_Y);
  text(8, 24, uh_word(u->state), u->state == UH_RUN ? C_OK : u->state == UH_OFF ? C_DIM : C_WARN, FONT_SMALL);
  if (u->state == UH_OFF || u->state == UH_PC) {
    txt(8, 48, "SEL: USB-Host einschalten", C_ACC);
    txt(8, 72, "Vorher Computer abziehen.", C_DIM);
    txt(8, 88, "Soundkarte ueber Hub mit", C_DIM);
    txt(8, 104, "Netzteil (oder Adapter mit", C_DIM);
    txt(8, 120, "5V-Einspeisung): FM-1 gibt", C_DIM);
    txt(8, 136, "selbst keine 5V aus.", C_DIM);
    txt(8, 160, "Zurueck zu Computer-USB:", C_DIM);
    txt(8, 176, "REC 2x (Neustart) / Aus-An", C_DIM);
    return;
  }
  info_line(44, "Geraet", u->name[0] ? u->name : "-");
  if (u->rate) {
    p = put_uint(b, u->rate / 1000);
    p = put(p, ".");
    p = put_uint(p, u->rate / 100 % 10);
    p = put(p, "k ");
    p = put_uint(p, u->bits);
    p = put(p, "bit ");
    p = put_uint(p, u->ch);
    put(p, u->uac == 2 ? "ch UAC2" : "ch UAC1");
    info_line(60, "Format", b);
    static const char *const SY[4] = {"-", "asynchron", "adaptiv", "synchron"};
    p = put(b, SY[u->sync & 3]);
    put(p, u->feedback ? " +FB" : "");
    info_line(76, "Takt", b);
  }
  p = put_uint(b, u->fill);
  p = put(p, " / ");
  p = put_uint(p, u->target);
  put(p, " Fr.");
  info_line(92, "Puffer", b);
  p = put(b, u->ppm < 0 ? "-" : "+");
  p = put_uint(p, (uint32_t)(u->ppm < 0 ? -u->ppm : u->ppm));
  put(p, " ppm");
  info_line(108, "Nachregelung", b);
  put_uint(b, u->pkts);
  info_line(124, "Pakete", b);
  p = put_uint(b, u->under);
  p = put(p, " / ");
  put_uint(p, u->over);
  info_line(140, "Unter/Ueberl.", b);
  p = put_uint(b, u->fbn);
  p = put(p, " / Err ");
  p = put_uint(p, u->errs);
  p = put(p, " / V");
  put_uint(p, u->variant);
  info_line(156, "Feedback", b);
  txt(8, 180, "SEL: neu verbinden", C_DIM);
  txt(8, 196, "REC 2x: Neustart/Computer", C_DIM);
}
static void usb_input(void) {
  if (button_pressed(BTN_SEL)) {
    if (app.uh.state == UH_OFF || app.uh.state == UH_PC) {
      usbh_enable(1);
      app_toast("USB-HOST AN");
    } else {
      usbh_reconnect();
      app_toast("NEU VERBINDEN");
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
      app_toast("NOCHMAL REC: NEUSTART");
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
  case ST_BT: app_bt_set(on); break;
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
  case ST_BT: setting_change(i, app.s.bt_on ? -1 : 1); return;
  case ST_HEADROOM: setting_change(i, app.s.auto_headroom ? -1 : 1); return;
  case ST_EQ: setting_change(i, app.s.eq_on ? -1 : 1); return;
  case ST_AUTOSAVE: setting_change(i, app.s.autosave ? -1 : 1); return;
  case ST_SOURCE:
  case ST_LIMITER:
  case ST_USB: setting_change(i, 1); return;
  case ST_BTRESTART: app_bt_restart(); break;
  case ST_SAVE:
    app_save_now();
    app_toast(app.save_rc == 0 ? "GESPEICHERT" : "SPEICHERN FEHLGESCHLAGEN");
    break;
  case ST_RESET:
    if (app.confirm) {
      app.confirm = 0;
      app_factory_reset();
    } else {
      app.confirm = 1;
      app_toast("NOCHMAL SEL: ZURUECKSETZEN");
    }
    break;
  case ST_INFO: go(SCR_INFO); return;
  case ST_USBHOST: go(SCR_USB); return;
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
  int scr = app.screen;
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
    app_toast(app.s.bypass ? "BYPASS: UNBEARBEITET" : "DSP AN");
    full = 1;
  }
  if (scr == SCR_USB) {
    usb_input();
  } else if (button_pressed(BTN_REC)) {
    aload.us_max = 0, aload.us_sum = 0, aload.us_n = 0, aload.bt_missing = 0;
    app.clips = 0, app.bt_drops = 0, app.bt_connects = app.bt_state >= BTS_CONNECTED;
    dsp.lim_min = Q28_ONE;
    app_toast("ZAEHLER ZURUECKGESETZT");
  }
  int pr = encoder(ENC_PRESETS);
  if (pr) {
    app_load_profile(step_profile(app.s.profile, pr > 0 ? 1 : -1));
    app.cursor[SCR_PROFILES] = app.s.profile;
    body = 1;
  }
  scr = app.screen;
  int sel = encoder(ENC_SELECT), alg = encoder(ENC_ALGORITHM);
  if (scr == SCR_EQ) {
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
    app_toast(app.save_rc == 0 ? "ALLES GESPEICHERT" : "SPEICHERN FEHLGESCHLAGEN");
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
  int key = app.bt_state | app.s.bypass << 4 | app.s.eq_on << 5 | app.screen << 6 | app.uh.state << 10;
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
