/* SPDX-License-Identifier: GPL-3.0-only */
/* btdsp: the fixed-point signal path (see dsp.h). */
#include "dsp.h"
#include "dsp_tables.h"

#define BARRIER() __asm__ volatile("" ::: "memory")
#define LIM_RELEASE (Q28_ONE >> 8) /* per granule: from -6 dB back to 0 dB in ~185 ms */
#define Y_LIMIT (1 << 28)          /* inside the chain: +30 dB above full scale, so no sum can overflow */

/* ---- arithmetic */
static uint64_t udiv64(uint64_t n, uint64_t d) { /* shift-subtract: no __udivdi3 needed */
  uint64_t q = 0, r = 0;
  int i = 63;
  while (i >= 0 && !(n >> i)) {
    i--;
  }
  for (; i >= 0; i--) {
    r = (r << 1) | ((n >> i) & 1u);
    if (r >= d) {
      r -= d;
      q |= (uint64_t)1 << i;
    }
  }
  return q;
}
int64_t sdiv64(int64_t n, int64_t d) {
  int neg = (n < 0) != (d < 0);
  uint64_t q = udiv64(n < 0 ? (uint64_t)-n : (uint64_t)n, d < 0 ? (uint64_t)-d : (uint64_t)d);
  return neg ? -(int64_t)q : (int64_t)q;
}
static inline int64_t mul28(int64_t a, int64_t b) { return (a * b) >> 28; }

void cordic_sincos(uint32_t phase, int32_t *s_q30, int32_t *c_q30) {
  int32_t z = (int32_t)phase, x = CORDIC_K_Q30, y = 0;
  int flip = 0;
  if (z > (1 << 30) || z < -(1 << 30)) { /* beyond +-90 degrees: turn by half a turn, then negate */
    z = (int32_t)(phase + 2147483648u);
    flip = 1;
  }
  for (int i = 0; i < 31; i++) {
    int32_t dx = y >> i, dy = x >> i;
    if (z >= 0) {
      x -= dx, y += dy, z -= (int32_t)CORDIC_ATAN[i];
    } else {
      x += dx, y -= dy, z += (int32_t)CORDIC_ATAN[i];
    }
  }
  *s_q30 = flip ? -y : y;
  *c_q30 = flip ? -x : x;
}

uint32_t ilog2_q16(uint64_t x) {
  int msb = 63;
  uint32_t t, idx, f;
  if (!x) {
    return 0;
  }
  while (!(x >> msb)) {
    msb--;
  }
  t = msb >= 31 ? (uint32_t)(x >> (msb - 31)) : (uint32_t)(x << (31 - msb)); /* [2^31, 2^32) */
  idx = (t >> 25) & 63u;
  f = (t >> 9) & 65535u;
  return (uint32_t)msb * 65536u + LOG2_FRAC_Q16[idx] + (((LOG2_FRAC_Q16[idx + 1] - LOG2_FRAC_Q16[idx]) * f) >> 16);
}

int32_t db10_of_q23(uint32_t peak) {
  if (!peak) {
    return -1200;
  }
  int64_t d = (int64_t)ilog2_q16(peak) - (int64_t)23 * 65536; /* log2(peak / 2^23), Q16 */
  int32_t v = (int32_t)((d * 15413 + (1 << 23)) >> 24);       /* x 20 log10(2) x 10, rounded */
  return v < -1200 ? -1200 : v;
}

int32_t gain_q28(int g2) {
  g2 = g2 < GAIN_MIN2 ? GAIN_MIN2 : g2 > GAIN_MAX2 ? GAIN_MAX2
                                                   : g2;
  return GAIN_Q28[g2 - GAIN_MIN2];
}

/* ---- filter design (RBJ's cookbook, in Q28 with int64 intermediates) */
void biquad_identity(biquad_t *c) {
  c->b0 = Q28_ONE;
  c->b1 = c->b2 = c->a1 = c->a2 = 0;
}
int biquad_is_identity(const biquad_t *c) { return c->b0 == Q28_ONE && !c->b1 && !c->b2 && !c->a1 && !c->a2; }

void eq_band_sanitize(eq_band_t *b) {
  uint16_t qmax = (b->type == EQ_LSHELF || b->type == EQ_HSHELF) ? EQ_QSHELF_MAX : EQ_Q_MAX;
  if (b->type >= EQ_TYPES) {
    b->type = EQ_PEAK;
  }
  b->on = b->on ? 1 : 0;
  b->gain2 = b->gain2 > EQ_GAIN2_MAX ? EQ_GAIN2_MAX : b->gain2 < -EQ_GAIN2_MAX ? -EQ_GAIN2_MAX
                                                                               : b->gain2;
  b->freq = b->freq < EQ_FREQ_MIN ? EQ_FREQ_MIN : b->freq > EQ_FREQ_MAX ? EQ_FREQ_MAX
                                                                         : b->freq;
  b->q100 = b->q100 < EQ_Q_MIN ? EQ_Q_MIN : b->q100 > qmax ? qmax
                                                           : b->q100;
  b->rsv = 0;
}

int biquad_design(const eq_band_t *in, biquad_t *c) {
  eq_band_t b = *in;
  int32_t s30, c30;
  int64_t b0, b1, b2, a0, a1, a2, k[5];
  eq_band_sanitize(&b);
  if (!b.on || (b.type <= EQ_HSHELF && b.gain2 == 0)) {
    biquad_identity(c);
    return 0;
  }
  cordic_sincos((uint32_t)(((uint64_t)b.freq * PHASE_PER_HZ_Q16) >> 16), &s30, &c30); /* w0 = 2 pi f / 44100 */
  const int64_t one = Q28_ONE, sn = s30 >> 2, co = c30 >> 2;
  const int64_t alpha = sdiv64(sn * 50, b.q100); /* sin / (2 Q) */
  const int64_t A = EQ_A_Q28[b.gain2 + EQ_G2_MAX], sqA = EQ_SQRTA_Q28[b.gain2 + EQ_G2_MAX];
  const int64_t ap1 = A + one, am1 = A - one, t = 2 * mul28(sqA, alpha);
  switch (b.type) {
  case EQ_PEAK: {
    int64_t aA = mul28(alpha, A), adA = sdiv64(alpha << 28, A);
    b0 = one + aA, b1 = -2 * co, b2 = one - aA;
    a0 = one + adA, a1 = -2 * co, a2 = one - adA;
    break;
  }
  case EQ_LSHELF:
    b0 = mul28(A, ap1 - mul28(am1, co) + t);
    b1 = 2 * mul28(A, am1 - mul28(ap1, co));
    b2 = mul28(A, ap1 - mul28(am1, co) - t);
    a0 = ap1 + mul28(am1, co) + t;
    a1 = -2 * (am1 + mul28(ap1, co));
    a2 = ap1 + mul28(am1, co) - t;
    break;
  case EQ_HSHELF:
    b0 = mul28(A, ap1 + mul28(am1, co) + t);
    b1 = -2 * mul28(A, am1 + mul28(ap1, co));
    b2 = mul28(A, ap1 + mul28(am1, co) - t);
    a0 = ap1 - mul28(am1, co) + t;
    a1 = 2 * (am1 - mul28(ap1, co));
    a2 = ap1 - mul28(am1, co) - t;
    break;
  case EQ_LPF:
    b1 = one - co, b0 = b2 = b1 / 2;
    a0 = one + alpha, a1 = -2 * co, a2 = one - alpha;
    break;
  default: /* EQ_HPF */
    b1 = -(one + co), b0 = b2 = (one + co) / 2;
    a0 = one + alpha, a1 = -2 * co, a2 = one - alpha;
    break;
  }
  if (a0 <= 0) {
    biquad_identity(c);
    return -1;
  }
  k[0] = b0, k[1] = b1, k[2] = b2, k[3] = a1, k[4] = a2;
  for (int i = 0; i < 5; i++) { /* normalise by a0, then everything must fit Q28 in int32 (|k| < 8) */
    int64_t v = k[i];
    if (v > ((int64_t)1 << 34) || v < -((int64_t)1 << 34)) {
      biquad_identity(c);
      return -1;
    }
    v = sdiv64(v << 28, a0);
    if (v >= ((int64_t)1 << 31) || v <= -((int64_t)1 << 31)) {
      biquad_identity(c);
      return -1;
    }
    k[i] = v;
  }
  c->b0 = (int32_t)k[0], c->b1 = (int32_t)k[1], c->b2 = (int32_t)k[2], c->a1 = (int32_t)k[3], c->a2 = (int32_t)k[4];
  return 0;
}

/* ---- the curve: |H|^2 = [(b0+b1+b2)^2 - 4(b0b1 + 4b0b2 + b1b2)p + 16 b0b2 p^2] / [the same of 1, a1, a2],
 * p = sin^2(w/2): no cancellation at low frequencies. Coefficients Q24, sums Q48. */
static uint32_t curve_p[CURVE_POINTS]; /* sin^2(w/2), Q24 */
void curve_init(void) {
  for (int i = 0; i < CURVE_POINTS; i++) {
    int32_t s, c;
    cordic_sincos(CURVE_PHASE[i] >> 1, &s, &c);
    curve_p[i] = (uint32_t)(((int64_t)s * s) >> 36);
  }
}
static uint64_t mag2(int64_t c0, int64_t c1, int64_t c2, int64_t p) {
  int64_t s = c0 + c1 + c2;
  int64_t m = s * s;
  int64_t pr = c0 * c1 + 4 * c0 * c2 + c1 * c2;
  m -= 4 * ((pr >> 24) * p);
  m += 16 * ((((c0 * c2) >> 24) * p >> 24) * p);
  return m < 1 ? 1u : (uint64_t)m;
}
void curve_eval(const biquad_t *c, int n, int16_t *db10) {
  for (int i = 0; i < CURVE_POINTS; i++) {
    int64_t acc = 0, p = curve_p[i];
    for (int k = 0; k < n; k++) {
      if (biquad_is_identity(&c[k])) {
        continue;
      }
      uint64_t num = mag2(c[k].b0 >> 4, c[k].b1 >> 4, c[k].b2 >> 4, p);
      uint64_t den = mag2(1 << 24, c[k].a1 >> 4, c[k].a2 >> 4, p);
      acc += (int64_t)ilog2_q16(num) - (int64_t)ilog2_q16(den);
    }
    int64_t v = (acc * 7707 + (1 << 23)) >> 24; /* 10 log10(2) x 10, rounded */
    db10[i] = (int16_t)(v > 30000 ? 30000 : v < -30000 ? -30000
                                                       : v);
  }
}

/* ---- the audio side */
static void params_copy(dsp_params_t *dst, const dsp_params_t *src) { /* (no memcpy in the audio path) */
  const int32_t *s = (const int32_t *)src;
  int32_t *d = (int32_t *)dst;
  for (unsigned i = 0; i < sizeof *dst / 4; i++) {
    d[i] = s[i];
  }
}
static void chain_copy(dsp_chain_t *dst, const dsp_chain_t *src) {
  const int32_t *s = (const int32_t *)src;
  int32_t *d = (int32_t *)dst;
  for (unsigned i = 0; i < sizeof *dst / 4; i++) {
    d[i] = s[i];
  }
}
void dsp_params_neutral(dsp_params_t *p) {
  for (int k = 0; k < EQ_BANDS; k++) {
    biquad_identity(&p->eq[k]);
  }
  p->pre_q28 = p->post_q28 = Q28_ONE;
  p->ceil_q23 = 0;
  p->xfade = 0;
}
void dsp_init(dsp_t *d) {
  uint8_t *z = (uint8_t *)d;
  for (unsigned i = 0; i < sizeof *d; i++) {
    z[i] = 0;
  }
  dsp_params_neutral(&d->tgt);
  params_copy(&d->slot[0], &d->tgt);
  params_copy(&d->slot[1], &d->tgt);
  for (int k = 0; k < EQ_BANDS; k++) {
    biquad_identity(&d->ch.c[k]);
  }
  d->ch.pre = d->ch.post = d->lim_g = Q28_ONE;
  d->lim_min = Q28_ONE;
}
int dsp_publish(dsp_t *d, const dsp_params_t *p) {
  uint32_t s;
  if (d->ack != d->pub) {
    return -2;
  }
  s = d->pub + 1;
  params_copy(&d->slot[s & 1u], p);
  BARRIER();
  d->pub = s;
  return 0;
}

static inline int32_t glide1(int32_t c, int32_t t) {
  int32_t e = t - c;
  return (e < 64 && e > -64) ? t : c + (e >> 3);
}
/* a gain glides like the coefficients (1/8 of the way each granule, ~12 ms), linear inside the granule */
static void gain_ramp(int32_t *lr, int32_t *cur, int32_t tgt, int glide) {
  int32_t g0 = *cur;
  if (g0 == Q28_ONE && tgt == Q28_ONE) {
    return;
  }
  tgt = glide ? glide1(g0, tgt) : g0;
  int32_t step = (tgt - g0) >> 6; /* DSP_SUB = 64 */
  for (unsigned i = 0; i < DSP_SUB; i++) {
    int32_t g = g0 + step * (int32_t)i;
    lr[2 * i] = (int32_t)(((int64_t)lr[2 * i] * g) >> 28);
    lr[2 * i + 1] = (int32_t)(((int64_t)lr[2 * i + 1] * g) >> 28);
  }
  *cur = tgt;
}
static inline int32_t clamp_y(int32_t v) { return v > Y_LIMIT ? Y_LIMIT : v < -Y_LIMIT ? -Y_LIMIT
                                                                                      : v; }
static void band(dsp_chain_t *h, int k, const biquad_t *t, int32_t *lr) {
  biquad_t *c = &h->c[k];
  if (t) { /* glide towards the target */
    c->b0 = glide1(c->b0, t->b0), c->b1 = glide1(c->b1, t->b1), c->b2 = glide1(c->b2, t->b2);
    c->a1 = glide1(c->a1, t->a1), c->a2 = glide1(c->a2, t->a2);
  }
  if (biquad_is_identity(c)) { /* nothing to do: keep the history as if it ran, so turning it on is smooth */
    for (int ch = 0; ch < 2; ch++) {
      h->x[k][ch][0] = h->y[k][ch][0] = lr[2 * (DSP_SUB - 1) + ch];
      h->x[k][ch][1] = h->y[k][ch][1] = lr[2 * (DSP_SUB - 2) + ch];
      h->err[k][ch] = 0;
    }
    return;
  }
  const int32_t b0 = c->b0, b1 = c->b1, b2 = c->b2, a1 = c->a1, a2 = c->a2;
  for (int ch = 0; ch < 2; ch++) {
    int32_t x1 = h->x[k][ch][0], x2 = h->x[k][ch][1], y1 = h->y[k][ch][0], y2 = h->y[k][ch][1];
    uint32_t e = h->err[k][ch];
    int32_t *p = lr + ch;
    for (unsigned i = 0; i < DSP_SUB; i++, p += 2) {
      int32_t xn = *p;
      int64_t acc = (int64_t)b0 * xn + (int64_t)b1 * x1 + (int64_t)b2 * x2 - (int64_t)a1 * y1 - (int64_t)a2 * y2 + e;
      int32_t yn = clamp_y((int32_t)(acc >> 28));
      e = (uint32_t)acc & (uint32_t)(Q28_ONE - 1);
      x2 = x1, x1 = xn, y2 = y1, y1 = yn;
      *p = yn;
    }
    h->x[k][ch][0] = x1, h->x[k][ch][1] = x2, h->y[k][ch][0] = y1, h->y[k][ch][1] = y2;
    h->err[k][ch] = e;
  }
}
/* one granule through a chain; tgt: glide towards it, 0: hold */
static void chain_run(dsp_chain_t *h, const dsp_params_t *tgt, int32_t *lr) {
  gain_ramp(lr, &h->pre, tgt ? tgt->pre_q28 : h->pre, !!tgt);
  for (int k = 0; k < EQ_BANDS; k++) {
    band(h, k, tgt ? &tgt->eq[k] : 0, lr);
  }
  gain_ramp(lr, &h->post, tgt ? tgt->post_q28 : h->post, !!tgt);
}
static inline uint32_t iabs(int32_t v) { return v < 0 ? (uint32_t)-v : (uint32_t)v; }
static uint32_t peak_of(const int32_t *lr) {
  uint32_t pk = 0;
  for (unsigned i = 0; i < 2 * DSP_SUB; i++) {
    uint32_t a = iabs(lr[i]);
    pk = a > pk ? a : pk;
  }
  return pk;
}
static int32_t lim_need(uint32_t peak, int32_t ceil) {
  if (peak <= (uint32_t)ceil) {
    return Q28_ONE;
  }
  return (int32_t)udiv64((uint64_t)ceil << 28, peak);
}
static void limiter(dsp_t *d, int32_t *lr) {
  uint32_t pk = peak_of(lr); /* this granule: it goes into the delay; the delayed one comes out */
  int32_t gs = d->lim_g, ge = Q28_ONE, ceil = d->tgt.ceil_q23;
  if (ceil > 0) {
    int32_t n1 = lim_need(d->la_peak, ceil), n2 = lim_need(pk, ceil);
    ge = gs + LIM_RELEASE;
    ge = ge > Q28_ONE ? Q28_ONE : ge;
    ge = n1 < ge ? n1 : ge;
    ge = n2 < ge ? n2 : ge;
  }
  for (unsigned i = 0; i < DSP_SUB; i++) {
    int32_t g = gs + (int32_t)((((int64_t)(ge - gs)) * (int32_t)i) >> 6);
    for (unsigned ch = 0; ch < 2; ch++) {
      int32_t out = d->la[2 * i + ch], in = lr[2 * i + ch];
      if (g != Q28_ONE) {
        out = (int32_t)(((int64_t)out * g) >> 28);
      }
      d->la[2 * i + ch] = in;
      lr[2 * i + ch] = out;
    }
  }
  d->lim_g = ge;
  d->la_peak = pk;
  if ((uint32_t)ge < d->lim_min) {
    d->lim_min = (uint32_t)ge;
  }
}

void dsp_process(dsp_t *d, int32_t *lr, uint32_t frames) {
  for (uint32_t at = 0; at + DSP_SUB <= frames; at += DSP_SUB, lr += 2 * DSP_SUB) {
    if (d->pub != d->ack) { /* a new parameter set */
      uint32_t s = d->pub;
      BARRIER();
      params_copy(&d->tgt, &d->slot[s & 1u]);
      BARRIER();
      d->ack = s;
      if (d->tgt.xfade) { /* the chain as it is fades out; the new one starts at its target, with the same history */
        chain_copy(&d->old, &d->ch);
        for (int k = 0; k < EQ_BANDS; k++) {
          d->ch.c[k] = d->tgt.eq[k];
        }
        d->ch.pre = d->tgt.pre_q28, d->ch.post = d->tgt.post_q28;
        d->xf = DSP_XFADE;
      }
    }
    uint32_t pk = peak_of(lr);
    if (pk > d->peak_in) {
      d->peak_in = pk;
    }
    if (d->xf > 0) { /* old chain on a copy, new chain in place, then a linear cross-fade */
      for (unsigned i = 0; i < 2 * DSP_SUB; i++) {
        d->tmp[i] = lr[i];
      }
      chain_run(&d->old, 0, d->tmp);
      chain_run(&d->ch, &d->tgt, lr);
      int32_t w0 = (DSP_XFADE - d->xf) * (Q28_ONE / DSP_XFADE); /* the new chain's weight at the granule's start */
      int32_t dw = (Q28_ONE / DSP_XFADE) >> 6;
      for (unsigned i = 0; i < DSP_SUB; i++) {
        int32_t w = w0 + dw * (int32_t)i;
        for (unsigned c = 0; c < 2; c++) {
          int64_t a = d->tmp[2 * i + c], b = lr[2 * i + c];
          lr[2 * i + c] = (int32_t)(a + (((b - a) * w) >> 28));
        }
      }
      d->xf--;
    } else {
      chain_run(&d->ch, &d->tgt, lr);
    }
    limiter(d, lr);
    pk = 0;
    for (unsigned i = 0; i < 2 * DSP_SUB; i++) { /* the last guard: 24 bits */
      int32_t v = lr[i];
      if (v > Q23_FULL || v < Q23_MIN) {
        v = v > 0 ? Q23_FULL : Q23_MIN;
        d->clips++;
      }
      lr[i] = v;
      uint32_t a = iabs(v);
      pk = a > pk ? a : pk;
    }
    if (pk > d->peak_out) {
      d->peak_out = pk;
    }
  }
}
