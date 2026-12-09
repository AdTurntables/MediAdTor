/* SPDX-License-Identifier: GPL-3.0-only */
/* btdsp: what main.c (state, audio, control) and ui.c (screens) share. */
#ifndef APP_H
#define APP_H
#include "fm1.h"
#include "dsp.h"


/* ---- profiles: 0..4 factory (read-only), 5 CUSTOM, 6..21 USER 01..16 */
typedef struct {
  eq_band_t band[EQ_BANDS];
} eq_set_t;
#define FACTORY_COUNT 5
#define PROFILE_CUSTOM FACTORY_COUNT
#define USER_SLOTS 16
#define PROFILE_COUNT (FACTORY_COUNT + 1 + USER_SLOTS)
extern const eq_set_t FACTORY[FACTORY_COUNT];
extern const char *const FACTORY_NAME[FACTORY_COUNT];
extern const char *const BAND_NAME[EQ_BANDS];
extern const char *const TYPE_NAME[EQ_TYPES];
void profile_name(int p, char out[12]);

enum { SRC_BT, SRC_USB, SRC_BOTH, SRC_COUNT };
enum { LIM_OFF, LIM_0, LIM_05, LIM_1, LIM_3, LIM_COUNT };

/* ---- what survives power-off (settings_save): only parameters, no audio */
#define SETTINGS_MAGIC 0x53445442u /* "BTDS" */
#define SETTINGS_VERSION 1u
#define USB_PAIR_ALL 15u
typedef struct {
  uint32_t magic, version;
  eq_set_t work;             /* the EQ as it is now */
  eq_set_t custom;           /* CUSTOM */
  eq_set_t user[USER_SLOTS]; /* USER 01..16 */
  uint8_t user_used[USER_SLOTS];
  uint8_t profile;  /* the profile last loaded */
  uint8_t modified; /* work was changed since */
  uint8_t eq_on, bypass, bt_on, source, auto_headroom, limiter, usb_out, autosave;
  int8_t in_gain2, out_gain2; /* 0.5 dB */
  uint8_t sel_band, usb_pair; /* usb_pair: the sound card's output pair 0.. (1/2, 3/4 ...), USB_PAIR_ALL */
  uint8_t bt_auto, lang;      /* bt_auto: 1 = the radio starts with the FM-1; 0 = only after SEL on the home screen */
                              /* lang: the screens' language, LANG_EN (0) or LANG_DE */
} settings_t;

#ifndef APP_BT_NAME
#define APP_BT_NAME "FM1 Community" /* what the phone sees (firmware.json bt_name) */
#endif

enum { LANG_EN, LANG_DE, LANG_COUNT };
#define L(en, de) (app.s.lang == LANG_DE ? (de) : (en)) /* a text in the language chosen */

/* ---- the running state */
enum { SCR_MAIN, SCR_EQ, SCR_PROFILES, SCR_SETTINGS, SCR_USB, SCR_INFO, SCR_COUNT };
enum { BTS_OFF, BTS_STARTING, BTS_WAITING, BTS_CONNECTED, BTS_PLAYING };
typedef struct {
  settings_t s;
  int screen, cursor[SCR_COUNT];
  int bt_state;
  int bt_hold; /* switched on, but the radio waits for the user's SEL: nothing connects by itself after power-on */
  uint32_t bt_since, bt_connects, bt_drops;
  int bt_rc;                 /* the last answer to bt_enable (0 taken, -1 invalid, -2 busy, -3 not ready) */
  uint8_t bt_feat, bt_ready; /* what the stack reports */
  uint32_t dirty_at, saved_at;
  int dirty, save_rc;
  int16_t curve[CURVE_POINTS];
  int16_t curve_max10; /* the EQ's highest point, dB x 10 */
  int headroom2;       /* what auto headroom takes off, 0.5 dB */
  /* meters, dB x 10 with a slow fall, and holds */
  int32_t m_in[2], m_out[2], gr10;
  uint32_t clip_until, clips;
  char toast[32];
  uint32_t toast_until;
  int confirm; /* a second SEL confirms (factory reset) */
  usbh_info_t uh; /* the USB sound card, as last polled */
  uint32_t uh_at;
} app_t;
extern app_t app;
extern dsp_t dsp;

/* audio-side statistics (written by audio(), read by loop()) */
typedef struct {
  volatile uint32_t blocks, us_max, us_sum, us_n, bt_missing;
} audio_load_t;
extern audio_load_t aload;

/* main.c: actions the screens call */
void app_apply(int xfade);    /* rebuild the DSP parameters from the settings and publish them */
void app_changed(void);       /* the settings changed: mark for saving */
void app_save_now(void);
void app_load_profile(int p); /* cross-fades */
void app_store_profile(int p);
void app_factory_reset(void);
void app_bt_set(int on);
void app_bt_restart(void);
void app_bt_confirm(void); /* the user's yes after power-on: start the radio */
void app_toast(const char *s);
int profile_valid(int p);

/* ui.c */
void ui_init(void);
void ui_input(void); /* one pass: buttons, encoders, keys */
void ui_draw(void);  /* what changed */
void ui_redraw(void);
void ui_curve_changed(void);
/* text helpers */
void fmt_db2(char *b, int g2);       /* 0.5 dB units: "+3.5" */
void fmt_db10(char *b, int32_t d10); /* dB x 10: "-12.3" */
void fmt_hz(char *b, unsigned hz);   /* "250", "1.20K", "12.5K" */
void fmt_q(char *b, unsigned q100);  /* "0.71" */
#endif
