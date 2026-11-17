/* SPDX-License-Identifier: GPL-3.0-only */
/* btdsp: the factory sound profiles. Band 1 is a low shelf (or a high-pass), 5 a high shelf, 2..4 peaks.
 * Gains in 0.5 dB, Q x 100. Kept gentle: a profile should never need more than a few dB of headroom. */
#include "app.h"

#define PK(f, g2, q) {EQ_PEAK, 1, g2, 0, f, q}
#define LS(f, g2, q) {EQ_LSHELF, 1, g2, 0, f, q}
#define HS(f, g2, q) {EQ_HSHELF, 1, g2, 0, f, q}
#define HP(f, q) {EQ_HPF, 1, 0, 0, f, q}

const eq_set_t FACTORY[FACTORY_COUNT] = {
    /* FLAT: every band neutral (0 dB), where they sit for editing */
    {{LS(80, 0, 71), PK(250, 0, 100), PK(1000, 0, 100), PK(3500, 0, 100), HS(10000, 0, 71)}},
    /* WARM: a fuller low end, softer top */
    {{LS(120, 6, 71), PK(300, 2, 80), PK(1000, 0, 100), PK(3500, -3, 100), HS(9000, -4, 71)}},
    /* BRIGHT: presence and air, a little less low-mid */
    {{LS(100, 0, 71), PK(300, -2, 100), PK(1500, 0, 100), PK(4000, 5, 90), HS(10000, 8, 71)}},
    /* BASS: the lows up, the mids left alone (a small cut where the shelf would muddy them) */
    {{LS(100, 12, 71), PK(250, -3, 120), PK(1000, 0, 100), PK(3500, 0, 100), HS(10000, 0, 71)}},
    /* VOCAL: rumble off, less boom, speech presence (2-5 kHz), softer sibilance */
    {{HP(100, 71), PK(300, -4, 100), PK(2500, 6, 100), PK(5000, 3, 200), HS(12000, -3, 71)}},
};
const char *const FACTORY_NAME[FACTORY_COUNT] = {"FLAT", "WARM", "BRIGHT", "BASS", "VOCAL"};
const char *const BAND_NAME[EQ_BANDS] = {"LOW", "LOW MID", "MID", "HIGH MID", "HIGH"};
const char *const TYPE_NAME[EQ_TYPES] = {"PEAK", "LOW SHELF", "HIGH SHELF", "HIGH PASS", "LOW PASS"};

void profile_name(int p, char out[12]) {
  const char *s = p < FACTORY_COUNT ? FACTORY_NAME[p] : p == PROFILE_CUSTOM ? "CUSTOM"
                                                                            : "USER ";
  int n = 0;
  while (s[n] && n < 11) {
    out[n] = s[n];
    n++;
  }
  if (p > PROFILE_CUSTOM) {
    int u = p - PROFILE_CUSTOM;
    out[n++] = (char)('0' + u / 10);
    out[n++] = (char)('0' + u % 10);
  }
  out[n] = 0;
}
