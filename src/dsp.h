/* SPDX-License-Identifier: GPL-3.0-only */
/* btdsp: the signal path, integers only (the FM-1 has no FPU and no float library).
 *
 *   in (Q23) -> input gain -> 5 biquads (EQ) -> output gain -> look-ahead limiter -> out (Q23)
 *
 * Samples are signed Q23 (+-8388607 = 0 dBFS) in int32, so there are 8 bits of headroom inside.
 * Coefficients are Q28. The biquads are direct form I with first-order error feedback (the
 * truncation error of each output goes into the next one), so low bands at low frequencies stay
 * clean. The control side (loop()) designs filters and publishes a parameter set; the audio side
 * picks it up at a block boundary and glides towards it (coefficients and gains), so nothing
 * clicks. Every glide between two stable biquads stays stable: the stable (a1, a2) form a
 * convex triangle.
 *
 * No float, no 64-bit division (own shift-subtract division), no libc. Host-testable: it
 * includes nothing of the platform. */
#ifndef DSP_H
#define DSP_H
#include <stdint.h>

#define EQ_BANDS 5
#define CURVE_POINTS 120 /* the curve's frequencies (tools/gen_dsp_tables.py makes the same number) */
#define DSP_SUB 64                /* frames per internal step: the glide and look-ahead granule */
#define DSP_LOOKAHEAD DSP_SUB     /* the limiter's look-ahead (constant latency, 1.45 ms) */
#define Q28_ONE (1 << 28)
#define Q23_FULL 8388607
#define Q23_MIN (-8388608)

enum { EQ_PEAK, EQ_LSHELF, EQ_HSHELF, EQ_HPF, EQ_LPF, EQ_TYPES };

/* one band as the user sets it (and as it is saved) */
typedef struct {
  uint8_t type;  /* EQ_* */
  uint8_t on;    /* 0 / 1 */
  int8_t gain2;  /* gain in 0.5 dB: -24..+24 (+-12 dB); unused by HPF / LPF */
  uint8_t rsv;
  uint16_t freq; /* Hz, 20..20000 */
  uint16_t q100; /* Q x 100: 30..1000 (shelves 30..200) */
} eq_band_t;

#define EQ_FREQ_MIN 20u
#define EQ_FREQ_MAX 20000u
#define EQ_GAIN2_MAX 24
#define EQ_Q_MIN 30u
#define EQ_Q_MAX 1000u
#define EQ_QSHELF_MAX 200u

typedef struct {
  int32_t b0, b1, b2, a1, a2; /* Q28, a0 = 1 */
} biquad_t;

/* ---- control side (loop()) */
void eq_band_sanitize(eq_band_t *b);              /* clamps every field into its range */
int biquad_design(const eq_band_t *b, biquad_t *c); /* 0 ok; -1: outside the safe range (c = identity) */
void biquad_identity(biquad_t *c);
int biquad_is_identity(const biquad_t *c);
int32_t gain_q28(int g2);                         /* 10^(g2 / 40), g2 in 0.5 dB, clamped to -48..+12 dB */

/* the curve: dB x 10 at CURVE_POINTS log-spaced frequencies (20 Hz .. 20 kHz) of a chain of biquads */
void curve_init(void); /* once: the sin^2 table */
void curve_eval(const biquad_t *c, int n, int16_t *db10);

/* dB x 10 of a Q23 peak (0 dBFS = 0; silence = -1200) */
int32_t db10_of_q23(uint32_t peak);

/* ---- what the control side hands to the audio side */
typedef struct {
  biquad_t eq[EQ_BANDS];
  int32_t pre_q28;  /* input gain (and auto headroom) */
  int32_t post_q28; /* output gain */
  int32_t ceil_q23; /* limiter ceiling; 0: limiter off */
  int32_t xfade;    /* 1: a big change (profile, bypass, a band on / off): cross-fade the old chain into the
                     * new one (DSP_XFADE granules) instead of gliding the coefficients */
} dsp_params_t;

#define DSP_XFADE 16 /* granules: 23 ms */

typedef struct { /* one filter chain: gains, biquads and their history */
  biquad_t c[EQ_BANDS];
  int32_t x[EQ_BANDS][2][2], y[EQ_BANDS][2][2]; /* [band][channel][n-1, n-2] */
  uint32_t err[EQ_BANDS][2];
  int32_t pre, post; /* current gains, Q28 */
} dsp_chain_t;

typedef struct {
  /* published by the control side: two slots, pub/ack sequence (one writer each) */
  dsp_params_t slot[2];
  volatile uint32_t pub, ack;
  /* the audio side's own */
  dsp_params_t tgt;
  dsp_chain_t ch, old; /* the chain, and the one fading out */
  int32_t xf;          /* granules of cross-fade left */
  int32_t tmp[2 * DSP_SUB];
  int32_t lim_g;       /* limiter gain at the start of the delayed granule, Q28 */
  uint32_t la_peak;    /* the delayed granule's peak */
  int32_t la[2 * DSP_LOOKAHEAD];
  /* meters (the audio side raises them, the control side reads and clears) */
  volatile uint32_t peak_in, peak_out, clips, lim_min;
} dsp_t;

void dsp_init(dsp_t *d); /* neutral, silent */
/* control side: 0 published; -2 the previous set isn't picked up yet (try again next pass) */
int dsp_publish(dsp_t *d, const dsp_params_t *p);
void dsp_params_neutral(dsp_params_t *p); /* all bands identity, gains 1, limiter off */
/* audio side: frames (a multiple of DSP_SUB) of interleaved L R Q23, in place */
void dsp_process(dsp_t *d, int32_t *lr, uint32_t frames);

/* helpers shared with the tests */
void cordic_sincos(uint32_t phase, int32_t *s_q30, int32_t *c_q30); /* phase: 2^32 per turn */
int64_t sdiv64(int64_t n, int64_t d);                                /* truncating; d != 0 */
uint32_t ilog2_q16(uint64_t x);                                       /* log2(x) x 65536, x >= 1 */
#endif
