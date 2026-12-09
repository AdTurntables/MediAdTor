/* SPDX-License-Identifier: GPL-3.0-only */
/* btdsp: the FM-1 as a Bluetooth audio receiver with a DSP. No sound of its own.
 *
 *   Bluetooth A2DP (SBC, decoded by M-VAVE's SDK, 44.1 kHz 16 bit stereo)  [and / or USB audio from a computer]
 *     -> audio(): Q23 -> dsp_process (input gain, 5-band EQ, output gain, limiter)
 *     -> the platform: MASTER knob -> the codec (3.5 mm jack), and the USB recording stream
 *
 * audio() runs in the audio interrupt (128 frames, 2.9 ms); loop() in the control task: the panel, the screen,
 * Bluetooth, the settings. They share the DSP's two-slot parameter hand-over (dsp_publish) and a few
 * one-writer volatile counters. */
#include "app.h"

app_t app;
dsp_t dsp;
audio_load_t aload;
static volatile uint8_t bt_playing; /* loop() -> audio(): Bluetooth says it plays (for the dropout count) */
static volatile uint8_t src_sel;    /* loop() -> audio(): SRC_* */

/* ---- the sound */
void audio(int32_t *out, uint32_t frames) {
  uint32_t t0 = micros();
  const int32_t *bt = 0, *usb = 0;
#if FOMA_BLUETOOTH
  if (src_sel != SRC_USB) {
    bt = bt_audio_in();
  }
#endif
#if FOMA_USB_AUDIO
  if (src_sel != SRC_BT) {
    usb = audio_in();
  }
#endif
  if (!bt && bt_playing && src_sel != SRC_USB) {
    aload.bt_missing++; /* playing, but no block came: an underrun upstream */
  }
  for (uint32_t i = 0; i < 2 * frames; i++) { /* Q15 in -> Q23 (16-bit samples stay exact) */
    int32_t v = 0;
    if (bt) {
      v += bt[i] * 256;
    }
    if (usb) {
      v += usb[i] * 256;
    }
    out[i] = v;
  }
  dsp_process(&dsp, out, frames);
  uint32_t us = micros() - t0;
  aload.us_max = us > aload.us_max ? us : aload.us_max;
  aload.us_sum += us;
  aload.us_n++;
  aload.blocks++;
}

/* ---- settings */
static void defaults(settings_t *s) {
  uint8_t *z = (uint8_t *)s;
  for (unsigned i = 0; i < sizeof *s; i++) {
    z[i] = 0;
  }
  s->magic = SETTINGS_MAGIC, s->version = SETTINGS_VERSION;
  s->work = s->custom = FACTORY[0];
  s->profile = 0;
  s->eq_on = 1, s->bt_on = 1, s->source = SRC_BT, s->auto_headroom = 1, s->limiter = LIM_05;
  s->usb_out = USB_OUT_FIXED, s->autosave = 1;
}
static void sanitize(settings_t *s) {
  for (int k = 0; k < EQ_BANDS; k++) {
    eq_band_sanitize(&s->work.band[k]);
    eq_band_sanitize(&s->custom.band[k]);
    for (int u = 0; u < USER_SLOTS; u++) {
      eq_band_sanitize(&s->user[u].band[k]);
    }
  }
  s->profile = s->profile < PROFILE_COUNT ? s->profile : 0;
  s->source = s->source < SRC_COUNT ? s->source : SRC_BT;
  s->limiter = s->limiter < LIM_COUNT ? s->limiter : LIM_05;
  s->usb_out = s->usb_out <= USB_OUT_OFF ? s->usb_out : USB_OUT_FIXED;
  s->in_gain2 = s->in_gain2 < -24 ? -24 : s->in_gain2 > 24 ? 24
                                                          : s->in_gain2;
  s->out_gain2 = s->out_gain2 < -48 ? -48 : s->out_gain2 > 12 ? 12
                                                              : s->out_gain2;
  s->sel_band = s->sel_band < EQ_BANDS ? s->sel_band : 0;
  s->bt_auto = s->bt_auto ? 1 : 0;
  s->lang = s->lang < LANG_COUNT ? s->lang : LANG_EN;
  s->usb_pair = s->usb_pair < 8u || s->usb_pair == USB_PAIR_ALL ? s->usb_pair : 0;
}
void app_changed(void) {
  app.dirty = 1;
  app.dirty_at = millis();
}
void app_save_now(void) {
  app.save_rc = settings_save(&app.s, sizeof app.s);
  app.saved_at = millis();
  if (app.save_rc == 0) {
    app.dirty = 0;
  }
}
void app_toast(const char *s) {
  int n = 0;
  while (s[n] && n < (int)sizeof app.toast - 1) {
    app.toast[n] = s[n];
    n++;
  }
  app.toast[n] = 0;
  app.toast_until = millis() + 1600;
}

/* ---- the DSP parameters */
static int pend, pend_x;
static void build(dsp_params_t *p, int xfade) {
  settings_t *s = &app.s;
  biquad_t c[EQ_BANDS];
  for (int k = 0; k < EQ_BANDS; k++) {
    biquad_design(&s->work.band[k], &c[k]);
  }
  curve_eval(c, EQ_BANDS, app.curve); /* the screen shows the EQ even when it is bypassed */
  int mx = 0;
  for (int i = 0; i < CURVE_POINTS; i++) {
    mx = app.curve[i] > mx ? app.curve[i] : mx;
  }
  app.curve_max10 = (int16_t)mx;
  app.headroom2 = s->eq_on && s->auto_headroom && mx > 0 ? (mx + 4) / 5 : 0; /* up to the next 0.5 dB */
  dsp_params_neutral(p);
  p->xfade = xfade;
  if (s->bypass) {
    return; /* everything neutral: the source, bit for bit (1.45 ms later) */
  }
  for (int k = 0; k < EQ_BANDS && s->eq_on; k++) {
    p->eq[k] = c[k];
  }
  p->pre_q28 = gain_q28(s->in_gain2 - app.headroom2);
  p->post_q28 = gain_q28(s->out_gain2);
  static const int8_t CEIL2[LIM_COUNT] = {0, 0, -1, -2, -6};
  p->ceil_q23 = s->limiter == LIM_OFF ? 0 : (int32_t)(((int64_t)Q23_FULL * gain_q28(CEIL2[s->limiter])) >> 28);
}
static void try_publish(void) {
  dsp_params_t p;
  if (!pend) {
    return;
  }
  build(&p, pend_x);
  if (dsp_publish(&dsp, &p) == 0) { /* else the audio side hasn't taken the last one: next pass */
    pend = 0, pend_x = 0;
  }
}
void app_apply(int xfade) {
  pend = 1;
  pend_x |= xfade;
  try_publish();
  ui_curve_changed();
}

/* ---- profiles */
int profile_valid(int p) { return p >= 0 && p < PROFILE_COUNT && (p <= PROFILE_CUSTOM || app.s.user_used[p - PROFILE_CUSTOM - 1]); }
static const eq_set_t *profile_set(int p) {
  return p < FACTORY_COUNT ? &FACTORY[p] : p == PROFILE_CUSTOM ? &app.s.custom
                                                               : &app.s.user[p - PROFILE_CUSTOM - 1];
}
void app_load_profile(int p) {
  char nm[12];
  if (!profile_valid(p)) {
    app_toast(L("Slot is empty", "Platz ist leer"));
    return;
  }
  app.s.work = *profile_set(p);
  app.s.profile = (uint8_t)p;
  app.s.modified = 0;
  app_apply(1);
  app_changed();
  profile_name(p, nm);
  app_toast(nm);
}
void app_store_profile(int p) {
  if (p < PROFILE_CUSTOM || p >= PROFILE_COUNT) {
    app_toast(L("Factory profile: read only", "Werksprofil: nur lesen"));
    return;
  }
  if (p == PROFILE_CUSTOM) {
    app.s.custom = app.s.work;
  } else {
    app.s.user[p - PROFILE_CUSTOM - 1] = app.s.work;
    app.s.user_used[p - PROFILE_CUSTOM - 1] = 1;
  }
  app.s.profile = (uint8_t)p;
  app.s.modified = 0;
  app_save_now();
  app_toast(app.save_rc == 0 ? L("Saved", "Gespeichert") : L("Saving failed", "Speichern fehlgeschlagen"));
}
void app_factory_reset(void) {
  int hold = app.bt_hold, lang = app.s.lang;
  defaults(&app.s);
  app.s.lang = (uint8_t)lang; /* (the language stays: the user reads it) */
  app_apply(1);
  if (!hold) { /* (waiting for SEL: the reset is no yes) */
    app_bt_set(app.s.bt_on);
  }
  app_save_now();
  app_toast(L("Factory settings", "Werkseinstellungen"));
}

/* ---- Bluetooth: the SDK runs the stack (pairing, A2DP, its own reconnection); we switch it and watch it */
/* audio and BLE MIDI together: the combination M-VAVE's own firmware always switches on (fm1_open app/project.c);
 * MIDI is not used here, it only keeps the stack in its usual configuration */
#define BT_FEATURES (BT_AUDIO | BT_MIDI)
static int bt_want = -1; /* an enable still to be accepted */
static uint32_t bt_restart_at;
void app_bt_set(int on) {
  app.s.bt_on = (uint8_t)!!on;
  app.bt_hold = 0; /* switched by hand: that is the yes */
  bt_want = on ? BT_FEATURES : 0;
}
void app_bt_confirm(void) {
  if (!app.bt_hold) {
    return;
  }
  app.bt_hold = 0;
  bt_want = BT_FEATURES;
  app_toast(L("Bluetooth starting", "Bluetooth startet"));
}
void app_bt_restart(void) {
  if (!app.s.bt_on) {
    return;
  }
  app.bt_hold = 0;
  bt_want = 0;
  bt_restart_at = millis() + 1500;
  app_toast(L("Bluetooth restarting", "Bluetooth startet neu"));
}
static void bt_poll(void) {
#if FOMA_BLUETOOTH
  static uint32_t at;
  bt_status_t st;
  if (bt_want >= 0) {
    int rc = bt_enable(bt_want);
    app.bt_rc = rc;
    if (rc == 0 || rc == -1) {
      bt_want = -1;
    }
  }
  if (bt_restart_at && (int32_t)(millis() - bt_restart_at) >= 0) {
    bt_restart_at = 0;
    bt_want = app.s.bt_on ? BT_FEATURES : 0;
  }
  if (millis() - at < 200) {
    return;
  }
  at = millis();
  bt_status(&st);
  app.bt_feat = st.features, app.bt_ready = st.ready;
  int was = app.bt_state, now;
  if (!app.s.bt_on || bt_restart_at || app.bt_hold) {
    now = BTS_OFF;
  } else if (!st.ready) {
    now = BTS_STARTING;
  } else if (st.audio_playing) {
    now = BTS_PLAYING;
  } else if (st.audio_connected) {
    now = BTS_CONNECTED;
  } else {
    now = BTS_WAITING;
  }
  if (now != was) {
    if (now >= BTS_CONNECTED && was < BTS_CONNECTED) {
      app.bt_connects++;
    }
    if (now == BTS_WAITING && was >= BTS_CONNECTED) {
      app.bt_drops++; /* the link went (the SDK tries to get it back; the phone may too) */
    }
    app.bt_state = now;
    app.bt_since = millis();
  }
  bt_playing = now == BTS_PLAYING;
#else
  app.bt_state = BTS_OFF;
#endif
}

/* ---- setup / loop */
void setup(void) {
  dsp_init(&dsp);
  curve_init();
  if (settings_load(&app.s, sizeof app.s) != 0 || app.s.magic != SETTINGS_MAGIC || app.s.version != SETTINGS_VERSION) {
    defaults(&app.s);
  }
  sanitize(&app.s);
  src_sel = app.s.source;
#if FOMA_HIRES_OUT
  usb_out_mode(app.s.usb_out);
  usbh_output(app.s.usb_pair == USB_PAIR_ALL ? UH_ALL : app.s.usb_pair);
#endif
  app.screen = SCR_MAIN;
  app.cursor[SCR_PROFILES] = app.s.profile;
  app_apply(0);
  if (app.s.bt_on && !app.s.bt_auto) {
    app.bt_hold = 1, bt_want = 0; /* the radio stays off until SEL: a phone that knows the FM-1 would connect by
                                   * itself and leave the device it was playing to */
  } else {
    app_bt_set(app.s.bt_on); /* early: the radio's start pauses the sound once */
  }
  bt_poll();
  ui_init();
}

void loop(void) {
  bt_poll();
  if (millis() - app.uh_at >= 250) {
    app.uh_at = millis();
    usbh_info(&app.uh);
  }
  try_publish();
  src_sel = app.s.source;
#if FOMA_HIRES_OUT
  usb_out_mode(app.s.usb_out);
#endif
  ui_input();
  /* save a while after the last change, and only when nothing plays: a flash write silences ~50 ms */
  if (app.dirty && app.s.autosave && millis() - app.dirty_at > 5000 && app.bt_state != BTS_PLAYING) {
    app_save_now();
  }
  ui_draw();
}
