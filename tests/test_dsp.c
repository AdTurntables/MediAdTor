/* SPDX-License-Identifier: GPL-3.0-only */
/* btdsp: host tests of src/dsp.c against a double-precision reference (RBJ cookbook).
 *   ./tests/run.sh   (compiles with the host clang in the toolchain container, runs, exits 1 on failure) */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/dsp.h"
#include "../src/dsp_tables.h"

static int fails, checks;
#define CHECK(cond, ...)                 \
  do {                                   \
    checks++;                            \
    if (!(cond)) {                       \
      fails++;                           \
      printf("  FAIL %s:%d: ", __FILE__, __LINE__); \
      printf(__VA_ARGS__);               \
      printf("\n");                      \
    }                                    \
  } while (0)

#define FS 44100.0
typedef struct { double b0, b1, b2, a1, a2; } dq;

static dq ref_design(const eq_band_t *in) {
  eq_band_t b = *in;
  eq_band_sanitize(&b);
  dq r = {1, 0, 0, 0, 0};
  if (!b.on || (b.type <= EQ_HSHELF && b.gain2 == 0)) return r;
  double A = pow(10, b.gain2 / 2.0 / 40), w = 2 * M_PI * b.freq / FS, cs = cos(w), sn = sin(w);
  double al = sn / (2 * b.q100 / 100.0), sq = sqrt(A), b0, b1, b2, a0, a1, a2;
  switch (b.type) {
  case EQ_PEAK: b0 = 1 + al * A, b1 = -2 * cs, b2 = 1 - al * A, a0 = 1 + al / A, a1 = -2 * cs, a2 = 1 - al / A; break;
  case EQ_LSHELF:
    b0 = A * ((A + 1) - (A - 1) * cs + 2 * sq * al); b1 = 2 * A * ((A - 1) - (A + 1) * cs);
    b2 = A * ((A + 1) - (A - 1) * cs - 2 * sq * al); a0 = (A + 1) + (A - 1) * cs + 2 * sq * al;
    a1 = -2 * ((A - 1) + (A + 1) * cs); a2 = (A + 1) + (A - 1) * cs - 2 * sq * al; break;
  case EQ_HSHELF:
    b0 = A * ((A + 1) + (A - 1) * cs + 2 * sq * al); b1 = -2 * A * ((A - 1) + (A + 1) * cs);
    b2 = A * ((A + 1) + (A - 1) * cs - 2 * sq * al); a0 = (A + 1) - (A - 1) * cs + 2 * sq * al;
    a1 = 2 * ((A - 1) - (A + 1) * cs); a2 = (A + 1) - (A - 1) * cs - 2 * sq * al; break;
  case EQ_LPF: b1 = 1 - cs, b0 = b2 = b1 / 2, a0 = 1 + al, a1 = -2 * cs, a2 = 1 - al; break;
  default: b1 = -(1 + cs), b0 = b2 = (1 + cs) / 2, a0 = 1 + al, a1 = -2 * cs, a2 = 1 - al; break;
  }
  r.b0 = b0 / a0, r.b1 = b1 / a0, r.b2 = b2 / a0, r.a1 = a1 / a0, r.a2 = a2 / a0;
  return r;
}
static double ref_mag_db(dq c, double f) {
  double w = 2 * M_PI * f / FS;
  double nr = c.b0 + c.b1 * cos(w) + c.b2 * cos(2 * w), ni = -c.b1 * sin(w) - c.b2 * sin(2 * w);
  double dr = 1 + c.a1 * cos(w) + c.a2 * cos(2 * w), di = -c.a1 * sin(w) - c.a2 * sin(2 * w);
  return 10 * log10((nr * nr + ni * ni) / (dr * dr + di * di));
}
static dq fx_to_d(biquad_t c) {
  dq r = {c.b0 / 268435456.0, c.b1 / 268435456.0, c.b2 / 268435456.0, c.a1 / 268435456.0, c.a2 / 268435456.0};
  return r;
}
static eq_band_t B(int type, int f, double db, double q) {
  eq_band_t b = {(uint8_t)type, 1, (int8_t)lround(db * 2), 0, (uint16_t)f, (uint16_t)lround(q * 100)};
  return b;
}

static void test_math(void) {
  printf("math: cordic, log2, division\n");
  double worst = 0;
  for (int i = 0; i < 200000; i++) {
    uint32_t ph = (uint32_t)i * 21474u + (uint32_t)(i * 7919);
    int32_t s, c;
    cordic_sincos(ph, &s, &c);
    double a = ph / 4294967296.0 * 2 * M_PI;
    double e = fmax(fabs(s / 1073741824.0 - sin(a)), fabs(c / 1073741824.0 - cos(a)));
    worst = fmax(worst, e);
  }
  printf("  cordic max error %.3g\n", worst);
  CHECK(worst < 3e-8, "cordic error %g", worst);
  worst = 0;
  for (uint64_t x = 1; x < ((uint64_t)1 << 62); x = x * 3 + 1) {
    double e = fabs(ilog2_q16(x) / 65536.0 - log2((double)x));
    worst = fmax(worst, e);
  }
  printf("  log2 max error %.3g (%.4f dB)\n", worst, worst * 6.0206);
  CHECK(worst < 1e-4, "log2 error %g", worst);
  srand(1);
  for (int i = 0; i < 100000; i++) {
    int64_t n = ((int64_t)rand() << 40) ^ ((int64_t)rand() << 20) ^ rand(), d = ((int64_t)rand() << 10) + 1;
    if (i & 1) n = -n;
    if (i & 2) d = -d;
    CHECK(sdiv64(n, d) == n / d, "sdiv64 %lld / %lld", (long long)n, (long long)d);
    if (fails > 5) break;
  }
  CHECK(db10_of_q23(Q23_FULL) == 0, "0 dBFS -> %d", db10_of_q23(Q23_FULL));
  CHECK(abs(db10_of_q23(Q23_FULL / 2) + 60) <= 1, "-6 dBFS -> %d", db10_of_q23(Q23_FULL / 2));
  CHECK(abs(db10_of_q23(8389) + 600) <= 1, "-60 dBFS -> %d", db10_of_q23(8389));
}

static void test_design(void) {
  printf("design: every type over a grid of frequency, gain and Q against the reference\n");
  int n = 0, bad = 0;
  double worst_c = 0, worst_db = 0;
  char where[160] = "";
  static const double QS[] = {0.3, 0.5, 0.707, 1, 2, 4, 10};
  for (int t = 0; t < EQ_TYPES; t++)
    for (double f = 20; f <= 20000; f *= 1.18)
      for (int g2 = -24; g2 <= 24; g2 += (t >= EQ_HPF ? 48 : 3))
        for (unsigned qi = 0; qi < sizeof QS / sizeof QS[0]; qi++) {
          eq_band_t b = B(t, (int)f, g2 / 2.0, QS[qi]);
          biquad_t c;
          int rc = biquad_design(&b, &c);
          n++;
          if (rc) { bad++; if (bad < 5) printf("  rejected type %d f %d g2 %d q %d\n", t, b.freq, b.gain2, b.q100); continue; }
          dq r = ref_design(&b), x = fx_to_d(c);
          double e = fmax(fmax(fabs(r.b0 - x.b0), fabs(r.b1 - x.b1)), fmax(fmax(fabs(r.b2 - x.b2), fabs(r.a1 - x.a1)), fabs(r.a2 - x.a2)));
          worst_c = fmax(worst_c, e);
          for (double fr = 20; fr < 20000; fr *= 1.5) {
            double d = fabs(ref_mag_db(r, fr) - ref_mag_db(x, fr));
            if (ref_mag_db(r, fr) > -60 && d > worst_db) {
              worst_db = d;
              snprintf(where, sizeof where, "type %d, %d Hz, %+.1f dB, Q %.2f, at %.0f Hz (%+.2f dB there)", t, b.freq, b.gain2 / 2.0, b.q100 / 100.0, fr,
                       ref_mag_db(r, fr));
            }
          }
        }
  printf("  %d designs, %d rejected, max coefficient error %.3g, max response error %.5f dB\n", n, bad, worst_c, worst_db);
  printf("  (largest response error: %s)\n", where);
  CHECK(bad == 0, "%d of the allowed settings were rejected", bad);
  /* Q28 holds 3.7e-9; the CORDIC's 1.6e-8 grows through the division by a0 of the shelves near Nyquist */
  CHECK(worst_c < 5e-7, "coefficient error %g", worst_c);
  CHECK(worst_db < 0.05, "response error %g dB", worst_db);
  biquad_t c;
  eq_band_t off = B(EQ_PEAK, 1000, 6, 1);
  off.on = 0;
  biquad_design(&off, &c);
  CHECK(biquad_is_identity(&c), "a band that is off is not identity");
  eq_band_t zero = B(EQ_PEAK, 1000, 0, 1);
  biquad_design(&zero, &c);
  CHECK(biquad_is_identity(&c), "0 dB peak is not identity");
  eq_band_t wild = {200, 7, 120, 9, 3, 65000};
  eq_band_sanitize(&wild);
  CHECK(wild.type == EQ_PEAK && wild.on == 1 && wild.gain2 == 24 && wild.freq == 20 && wild.q100 == 1000, "sanitize");
}

static void test_curve(void) {
  printf("curve: the display's response against the reference\n");
  curve_init();
  eq_band_t bs[EQ_BANDS] = {B(EQ_LSHELF, 80, 6, 0.7), B(EQ_PEAK, 250, -4, 1.4), B(EQ_PEAK, 1000, 3, 0.7), B(EQ_PEAK, 4000, -6, 4), B(EQ_HSHELF, 12000, 5, 0.7)};
  biquad_t c[EQ_BANDS];
  dq r[EQ_BANDS];
  for (int k = 0; k < EQ_BANDS; k++) biquad_design(&bs[k], &c[k]), r[k] = ref_design(&bs[k]);
  int16_t db10[CURVE_POINTS];
  curve_eval(c, EQ_BANDS, db10);
  double worst = 0;
  for (int i = 0; i < CURVE_POINTS; i++) {
    double f = CURVE_PHASE[i] / 4294967296.0 * FS, s = 0;
    for (int k = 0; k < EQ_BANDS; k++) s += ref_mag_db(r[k], f);
    worst = fmax(worst, fabs(s - db10[i] / 10.0));
  }
  printf("  max curve error %.3f dB\n", worst);
  CHECK(worst < 0.15, "curve error %g dB", worst);
}

/* run a stereo signal through dsp_process in blocks of 128 */
static void run(dsp_t *d, const double *inl, const double *inr, double *outl, double *outr, int n) {
  int32_t blk[256];
  for (int at = 0; at + 128 <= n; at += 128) {
    for (int i = 0; i < 128; i++) blk[2 * i] = (int32_t)lrint(inl[at + i]), blk[2 * i + 1] = (int32_t)lrint(inr[at + i]);
    dsp_process(d, blk, 128);
    for (int i = 0; i < 128; i++) outl[at + i] = blk[2 * i], outr[at + i] = blk[2 * i + 1];
  }
}
static void set2(dsp_t *d, const eq_band_t *bs, int pre2, int post2, int ceil, int xfade) {
  dsp_params_t p;
  dsp_params_neutral(&p);
  for (int k = 0; k < EQ_BANDS; k++) biquad_design(&bs[k], &p.eq[k]);
  p.pre_q28 = gain_q28(pre2), p.post_q28 = gain_q28(post2), p.ceil_q23 = ceil, p.xfade = xfade;
  /* (picked up by the next dsp_process: the signal goes on, no gap) */
  int rc = dsp_publish(d, &p);
  CHECK(rc == 0, "publish refused");
}
static void set(dsp_t *d, const eq_band_t *bs, int pre2, int post2, int ceil) { set2(d, bs, pre2, post2, ceil, 0); }
static void test_publish(void) {
  printf("publish: one set at a time, picked up at the next granule\n");
  static dsp_t d;
  dsp_params_t p;
  int32_t blk[128] = {0};
  dsp_init(&d);
  dsp_params_neutral(&p);
  p.post_q28 = gain_q28(-12);
  CHECK(dsp_publish(&d, &p) == 0, "first publish");
  CHECK(dsp_publish(&d, &p) == -2, "second publish before pick-up not refused");
  dsp_process(&d, blk, 64);
  CHECK(d.tgt.post_q28 == gain_q28(-12), "not picked up");
  CHECK(dsp_publish(&d, &p) == 0, "publish after pick-up refused");
}

#define N (44100 * 2)
static double il[N], ir[N], ol[N], orr[N];

static void test_passthrough(void) {
  printf("passthrough: neutral settings are bit-exact, delayed by the look-ahead\n");
  static dsp_t d;
  dsp_init(&d);
  srand(7);
  for (int i = 0; i < N; i++) il[i] = (double)((rand() % 65536 - 32768) * 256), ir[i] = (double)((rand() % 65536 - 32768) * 256);
  run(&d, il, ir, ol, orr, N);
  int bad = 0;
  for (int i = DSP_LOOKAHEAD; i < N - 256; i++) bad += ol[i] != il[i - DSP_LOOKAHEAD] || orr[i] != ir[i - DSP_LOOKAHEAD];
  CHECK(bad == 0, "%d samples differ", bad);
  CHECK(d.clips == 0, "clips %u", d.clips);
}

static void test_response(void) {
  printf("response: sines through the fixed-point chain against the reference\n");
  eq_band_t bs[EQ_BANDS] = {B(EQ_LSHELF, 100, 6, 0.7), B(EQ_PEAK, 300, -6, 2), B(EQ_PEAK, 1000, 4, 1), B(EQ_PEAK, 3500, -3, 3), B(EQ_HSHELF, 10000, 4, 0.7)};
  static const double FR[] = {25, 60, 100, 200, 300, 500, 1000, 2000, 3500, 6000, 10000, 16000};
  double worst = 0, worst_err = -999, worst_nf = -999;
  for (unsigned fi = 0; fi < sizeof FR / sizeof FR[0]; fi++) {
    static dsp_t d;
    dsp_init(&d);
    set(&d, bs, -12, 0, 0);
    double f = FR[fi], amp = 0.25 * 8388607;
    for (int i = 0; i < N; i++) il[i] = ir[i] = amp * sin(2 * M_PI * f * i / FS);
    run(&d, il, ir, ol, orr, N);
    /* the same chain in double precision with the same (quantised) coefficients: what differs is the
     * fixed-point noise and distortion */
    static double ref[N];
    {
      double x1[EQ_BANDS] = {0}, x2[EQ_BANDS] = {0}, y1[EQ_BANDS] = {0}, y2[EQ_BANDS] = {0}, g = pow(10, -6 / 20.0);
      for (int i = 0; i < N; i++) {
        double v = lrint(il[i]) * g;
        for (int k = 0; k < EQ_BANDS; k++) {
          biquad_t c;
          biquad_design(&bs[k], &c);
          dq q = fx_to_d(c);
          double y = q.b0 * v + q.b1 * x1[k] + q.b2 * x2[k] - q.a1 * y1[k] - q.a2 * y2[k];
          x2[k] = x1[k], x1[k] = v, y2[k] = y1[k], y1[k] = y, v = y;
        }
        ref[i] = v;
      }
    }
    int a = N / 2, n = (int)(floor((N / 2 - 256) * f / FS) * FS / f); /* whole periods */
    double res = 0, sig = 0, so = 0;
    for (int i = a; i < a + n; i++) {
      double e = ol[i] - ref[i - DSP_LOOKAHEAD];
      res += e * e, sig += ref[i - DSP_LOOKAHEAD] * ref[i - DSP_LOOKAHEAD], so += ol[i] * ol[i];
    }
    double gain = sqrt(so / n) * sqrt(2) / amp, nf = 10 * log10(res / n / (8388607.0 * 8388607.0) + 1e-30);
    worst_nf = fmax(worst_nf, nf);
    double expect = -6;
    for (int k = 0; k < EQ_BANDS; k++) expect += ref_mag_db(ref_design(&bs[k]), f);
    double got = 20 * log10(gain), snr = 10 * log10(sig / (res + 1e-30));
    worst = fmax(worst, fabs(got - expect));
    worst_err = fmax(worst_err, -snr);
    printf("  %6.0f Hz: expected %+7.3f dB, got %+7.3f dB, error %6.1f dB below the signal, %6.1f dBFS\n", f, expect, got, -snr, nf);
  }
  CHECK(worst < 0.01, "response error %g dB", worst);
  CHECK(worst_err < -100, "noise + distortion %g dB below the signal", worst_err);
  CHECK(worst_nf < -120, "noise + distortion %g dBFS (a 16-bit source has -98)", worst_nf);
}

static void test_limiter(void) {
  printf("limiter: +9 dB over the ceiling never passes it\n");
  static dsp_t d;
  dsp_init(&d);
  eq_band_t flat[EQ_BANDS] = {0};
  int ceil = (int)(8388607 * pow(10, -0.5 / 20));
  set(&d, flat, 0, 0, ceil);
  srand(3);
  for (int i = 0; i < N; i++) {
    double env = (i / 11025) % 2 ? 2.8 : 0.3; /* bursts: +9 dB over full scale, then quiet */
    il[i] = env * 8388607 * sin(2 * M_PI * 220 * i / FS), ir[i] = env * 8388607 * ((rand() % 2001) - 1000) / 1000.0;
  }
  /* the input itself exceeds 24 bits here: the chain has headroom, the limiter brings it down */
  run(&d, il, ir, ol, orr, N);
  double mx = 0;
  for (int i = 0; i < N; i++) mx = fmax(mx, fmax(fabs(ol[i]), fabs(orr[i])));
  printf("  peak out %.0f, ceiling %d (%.3f dBFS), clips %u, min gain %.2f dB\n", mx, ceil, 20 * log10(mx / 8388607), d.clips, 20 * log10(d.lim_min / 268435456.0));
  CHECK(mx <= ceil + 2, "peak %g over ceiling %d", mx, ceil);
  CHECK(d.clips == 0, "clips %u", d.clips);
}

/* clicks: a step in the output shows as a spike of the second difference y[n] - 2y[n-1] + y[n-2]; for a sine
 * it is amp (2 pi f / fs)^2. Compare what happens during changes with the louder steady state. Level: the
 * output's peak during a change must stay within the two steady states (no swell). */
static void smooth_run(const char *what, int xfade, int small, int pre_b) {
  static dsp_t d;
  dsp_init(&d);
  eq_band_t a[EQ_BANDS] = {B(EQ_PEAK, 1000, 0, 1)}, b[EQ_BANDS] = {B(EQ_PEAK, 1000, 12, 4)};
  double f = 1000, amp = 0.2 * 8388607;
  int32_t blk[256];
  double y1 = 0, y2 = 0, d2_steady = 0, d2_change = 0, pk_steady = 0, pk_change = 0;
  int phase = 0;
  long n = 0;
  for (int k = 0; k < 2000; k++) {
    int in_change;
    if (small) { /* an encoder: +0.5 dB every 12 ms up to +12, then down again */
      int step = k / 4 % 48, g = step < 24 ? step : 48 - step;
      eq_band_t c[EQ_BANDS] = {B(EQ_PEAK, 1000, g / 2.0, 4)};
      if (k % 4 == 0) set2(&d, c, 0, 0, 0, 0);
      in_change = k >= 200;
    } else {
      if (k % 100 == 50) phase ^= 1, set2(&d, phase ? b : a, phase ? pre_b : 0, 0, 0, xfade);
      in_change = k % 100 >= 50 && k % 100 < 80;
    }
    for (int i = 0; i < 128; i++, n++) blk[2 * i] = blk[2 * i + 1] = (int32_t)lrint(amp * sin(2 * M_PI * f * n / FS));
    dsp_process(&d, blk, 128);
    for (int i = 0; i < 128; i++) {
      double y = blk[2 * i], dd = fabs(y - 2 * y1 + y2);
      y2 = y1, y1 = y;
      if (k < 120) continue;
      if (in_change) d2_change = fmax(d2_change, dd), pk_change = fmax(pk_change, fabs(y));
      else d2_steady = fmax(d2_steady, dd), pk_steady = fmax(pk_steady, fabs(y));
    }
  }
  if (small) { /* the steady reference: the loudest the encoder reaches, +12 dB */
    d2_steady = amp * 3.981 * pow(2 * M_PI * f / FS, 2), pk_steady = amp * 3.981;
  }
  printf("  %s: second difference %.0f in changes, %.0f steady (%.2fx); peak %.0f against %.0f (%+.2f dB)\n", what, d2_change, d2_steady,
         d2_change / d2_steady, pk_change, pk_steady, 20 * log10(pk_change / pk_steady));
  CHECK(d2_change < d2_steady * 1.15, "%s: a click (second difference %g against %g)", what, d2_change, d2_steady);
  CHECK(pk_change < pk_steady * 1.06, "%s: the level swells by %.2f dB", what, 20 * log10(pk_change / pk_steady));
}
static void test_smooth(void) {
  printf("switching: no clicks, no level bumps\n");
  /* with "auto headroom": +12 dB at 1 kHz, and -12 dB before it, so the same level at 1 kHz in both states */
  smooth_run("profile switch (headroom), cross-fade", 1, 0, -24);
  smooth_run("profile switch (+12 dB), cross-fade", 1, 0, 0);
  smooth_run("encoder steps, glide", 0, 1, 0);
}

static void test_torture(void) {
  printf("torture: full-scale noise, random settings every 3 ms for 60 s\n");
  static dsp_t d;
  dsp_init(&d);
  srand(11);
  int32_t blk[256];
  unsigned long long blocks = 0;
  for (int k = 0; k < 44100 * 60 / 128; k++) {
    if (rand() % 1 == 0) {
      eq_band_t bs[EQ_BANDS];
      for (int j = 0; j < EQ_BANDS; j++) {
        bs[j].type = (uint8_t)(rand() % EQ_TYPES), bs[j].on = (uint8_t)(rand() % 2), bs[j].gain2 = (int8_t)(rand() % 49 - 24);
        bs[j].freq = (uint16_t)(20 + rand() % 19981), bs[j].q100 = (uint16_t)(30 + rand() % 971), bs[j].rsv = 0;
      }
      dsp_params_t p;
      dsp_params_neutral(&p);
      for (int j = 0; j < EQ_BANDS; j++) CHECK(biquad_design(&bs[j], &p.eq[j]) == 0, "rejected");
      p.pre_q28 = gain_q28(rand() % 121 - 96), p.post_q28 = gain_q28(rand() % 121 - 96), p.ceil_q23 = rand() % 2 ? 8000000 : 0;
      p.xfade = rand() % 3 == 0;
      dsp_publish(&d, &p);
    }
    for (int i = 0; i < 256; i++) blk[i] = (rand() % 2 ? 1 : -1) * (rand() % 8388608);
    dsp_process(&d, blk, 128);
    for (int i = 0; i < 256; i++) CHECK(blk[i] >= Q23_MIN && blk[i] <= Q23_FULL, "out of range %d", blk[i]);
    blocks++;
    if (fails > 10) break;
  }
  printf("  %llu blocks, clips %u (allowed: limiter off with gains up to +36 dB)\n", blocks, d.clips);
  /* after it all: neutral again -> must settle back to clean passthrough */
  eq_band_t flat[EQ_BANDS] = {0};
  set(&d, flat, 0, 0, 0);
  for (int k = 0; k < 400; k++) {
    for (int i = 0; i < 256; i++) blk[i] = 1000 * (i % 7);
    dsp_process(&d, blk, 128);
  }
  for (int k = 0; k < EQ_BANDS; k++) CHECK(biquad_is_identity(&d.ch.c[k]), "band %d did not settle to identity", k);
  CHECK(d.ch.pre == Q28_ONE && d.ch.post == Q28_ONE && d.lim_g == Q28_ONE && d.xf == 0, "gains did not settle");
  int bad = 0; /* and bit-exact again: the input of 64 frames ago */
  for (int i = 2 * DSP_LOOKAHEAD; i < 256; i++) bad += blk[i] != 1000 * ((i - 2 * DSP_LOOKAHEAD) % 7);
  CHECK(bad == 0, "%d samples not bit-exact after settling", bad);
}

int main(void) {
  test_math();
  test_design();
  test_curve();
  test_publish();
  test_passthrough();
  test_response();
  test_limiter();
  test_smooth();
  test_torture();
  printf("\n%d checks, %d failed\n", checks, fails);
  return fails ? 1 : 0;
}
