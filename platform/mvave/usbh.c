/* SPDX-License-Identifier: MPL-2.0
 * USB host to a USB sound card, on M-VAVE's FM1 SDK (the "mvave" platform).
 *
 * Built on felucca-bsp's USB MIDI host (chip/usb_host.c, chip/fm1_usb.h, MPL-2.0):
 *   Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments (register layer)
 *   Copyright (C) 2026 Adrien Tibi (Recursive Field Instruments) and Kerem Kilic (Ellic Studio)
 *   (enumeration, hub handling, PHY setup), ported from Melodee; see felucca-bsp's NOTICE.
 * The sound card part (UAC 1 / UAC 2 descriptors, sample rate, isochronous OUT, explicit feedback,
 * the resampler and its fill control) and the SDK glue: Copyright (C) 2026 FM1 BT-USB-Bruecke, MPL-2.0.
 *
 * How it sits beside M-VAVE's library: the library runs the port as a computer-facing device from its own
 * interrupt (usb0_g_isr, IRQ 9). It initialises USB once at boot and never again. Host mode takes the controller
 * from it: CON0 is rewritten without SIEIE/SOFIE and every SIE interrupt enable is 0, so the library's interrupt
 * never fires again. Its USB audio and MIDI transports are left alone (port.c stops calling them). There is no
 * way back to device mode inside the library: leaving host mode restarts the FM-1 (mv_reboot).
 *
 *   control task (mv_usbh_task)  waits for a device, resets the bus, enumerates (direct or behind one hub),
 *                                picks an audio OUT streaming alternate setting, sets the sample rate, starts the stream
 *   panel interrupt, 10 kHz      (mv_usbh_isr, RAM code) once the stream runs: one isochronous packet a frame on
 *                                host EP4, the explicit feedback (if any) on host EP3; nothing else touches the SIE then
 *   audio interrupt              (mv_usbh_push) 128 frames of the FM-1's output into a ring
 *
 * The FM-1's audio clock (~44118 Hz) and the card's (44.1 or 48 kHz, its own crystal when asynchronous) differ:
 * a 4-point Hermite resampler reads the ring at a step a PI loop keeps on a fill of ~4 ms. */
#include <stdint.h>
#ifdef USBH_TEST /* tests/usbh_test.c: the same code against a model of the SIE and the devices */
#include "usbh_test_hw.h"
#else
#include "fm1.h"
#include "fm1_device.h"
#include "bridge.h"
#define R32(a) (*(volatile uint32_t *)(uintptr_t)(a))
#define CSYNC() __asm__ volatile("csync" ::: "memory")
#define SSYNC() __asm__ volatile("ssync" ::: "memory")
#endif

/* ------------------------------------------------------------ registers (felucca-bsp chip/fm1_usb.h) --- */
#define USB_CON0 R32(0x11800u)
#define USB_CON1 R32(0x11804u)
#define USB_EP0_CNT R32(0x11808u)
#define USB_EP0_ADR R32(0x11818u)
#define USB_EP_RADR(n) R32(0x11820u + 8u * ((n) - 1u)) /* EP1..3 */
#define USB_EP3_CNT R32(0x11814u)
#define USB_EP4_CNT R32(0x11834u)
#define USB_EP4_TADR R32(0x11838u)
#define USB_EP4_RADR R32(0x1183Cu)
#define USB_IO_CON0 R32(0x51000u)

enum { S_FADDR = 0, S_POWER = 1, S_INTRTX1E = 7, S_INTRTX2E = 8, S_INTRRX1E = 9, S_INTRRX2E = 10, S_INTRUSBE = 11,
       S_FRAME1 = 12, S_INDEX = 14, S_DEVCTL = 15, S_TXMAXP = 16, S_CSR0 = 17, S_TXCSR1 = 17, S_TXCSR2 = 18,
       S_RXMAXP = 19, S_RXCSR1 = 20, S_RXCSR2 = 21, S_COUNT0 = 22, S_RXCOUNT1 = 22, S_RXCOUNT2 = 23,
       S_TXTYPE = 24, S_TXINTERVAL = 25, S_RXTYPE = 26, S_RXINTERVAL = 27 };

#ifndef UH_LPF /* the fill's loop: low-pass (2^n ms), proportional and integral shifts (tests/usbh_test.c) */
#define UH_LPF 9 /* chosen by a sweep in the test: the jitter's sidebands below -80 dB, 300 ppm caught in seconds */
#define UH_P 6
#define UH_I 15
#endif
#define EP_TX 4u /* host endpoint of the isochronous OUT stream (EP4: the one the device side streams on) */
#define EP_FB 3u /* host endpoint of the feedback IN */

/* --------------------------------------------------------------------------------------------- state --- */
#define RB 1024u /* ring frames (a power of two) */
static int32_t rb[RB * 2] __attribute__((aligned(4)));
static volatile uint32_t rb_w, rb_r; /* frames written (audio ISR), integer read position (panel ISR) */

static uint8_t ep0buf[64 + 4] __attribute__((aligned(4)));
static uint8_t txbuf[2][1024 + 64] __attribute__((aligned(4)));
static uint8_t fbbuf[64 + 4] __attribute__((aligned(4)));
static uint8_t cfgd[512]; /* a configuration descriptor, cut short if longer */

typedef struct {
  uint8_t iface, alt, uac2, ep, attr, interval, fb_ep, fb_interval;
  uint8_t ch, sub, bits, nrates, cont, link, clock, ok;
  uint16_t mps;
  uint32_t rates[6], rmin, rmax;
} alt_t;
#define MAX_ALTS 8u
static alt_t alts[MAX_ALTS];
static uint8_t nalts;

static struct {
  uint8_t want, on, state, tried, seen, line_idle, answered;
  uint8_t next_addr, dev, poll_h, poll_p;
  uint8_t dev_h, dev_p;   /* the hub (index, 0xFF: none) and the port the card is on */
  volatile uint8_t gone;  /* the ISR: that port lost the card */
  uint8_t ac_iface;
  volatile uint8_t run, fault, primed, variant;
  uint8_t diag, diag_depth, diag_port, retries; /* where the last device failed (MV_UD_*), its hub level and port */
  uint16_t vid, pid;                            /* the last device seen */
  /* what the page shows: the failure deepest behind the hubs. A hub's own card reader (no audio, level 1) is not
   * to hide why the interface behind its own hub (level 3) failed. */
  uint8_t r_diag, r_depth, r_port;
  uint16_t r_vid, r_pid;
  volatile uint8_t pair; /* the channel pair the output goes to (0: 1/2, 1: 3/4, ...), MV_UH_ALL: every pair */
  /* the stream */
  uint8_t ep, interval, fb_ep, fb_interval, ch, sub, bits, uac2, sync, nmax, fsz;
  uint32_t rate, retry_ms, t_ms, poll_ms, again_ms;
  /* the ISR */
  uint8_t div, idle, last_frame, tog, stuck;
  uint32_t out_acc, out_q16;       /* frames a millisecond, Q16: nominal */
  uint32_t rate2, q2;              /* the other rate (44.1 <-> 48 kHz), taken when the card's feedback says so; 0: none */
  int32_t step2;
  uint8_t fb_off;                  /* feedback values in a row that fit the other rate */
  volatile uint32_t fb_q16;         /* from the feedback endpoint, 0 = none yet */
  uint32_t frac;                    /* read position's fraction, Q20 */
  uint16_t box[29];                 /* the fill over the last 29 ms (~10 blocks of 128: their sawtooth averages out) */
  uint8_t box_i;
  int32_t box_sum;
  int32_t step_nom, step;           /* input frames per output frame, Q20 */
  int32_t fill_f, integ;            /* the fill (Q8 frames), the PI's integral */
  uint32_t target;                  /* the fill aimed at, frames */
  volatile uint32_t pkts, under, over, fbn, errs, variants, sie_to;
  int32_t ppm;
  char name[32];
} uh;

/* the hubs on the way to the card: a hub on the port and one behind it (two levels: a powered hub and the hub inside
 * an interface that has its own). ports 0 = a free slot. parent / pport: where it sits (parent 0xFF:
 * on the FM-1's port). All full speed, so no transaction translator and no PRE: low speed devices are left out. */
#define MAX_HUBS 8u
#define HUB_LEVELS 4u /* (big hubs are two hub chips in a row: such a hub and an interface's own hub make three) */
static struct {
  uint8_t addr, mps, ports, parent, pport, fail; /* fail: ports with a device that did not answer (tried again) */
} hubs[MAX_HUBS];
static void fail(uint8_t step) {
  uh.diag = step;
  if (!uh.r_diag || uh.diag_depth >= uh.r_depth) {
    uh.r_diag = step, uh.r_depth = uh.diag_depth, uh.r_port = uh.diag_port, uh.r_vid = uh.vid, uh.r_pid = uh.pid;
  }
}

/* the panel interrupt reads uh.* and the ring; these few are all the control task changes while it runs */
static FM1_AUDIO_CODE void publish(void) { CSYNC(); }

/* ----------------------------------------------------------------------------------------------- SIE --- */
#ifndef USBH_TEST
static FM1_AUDIO_CODE void sie_wr(uint32_t r, uint32_t v) {
  uint32_t n = 20000;
  if (!(USB_CON0 & 4u)) {
    return;
  }
  USB_CON1 = ((r << 8) & 0xFFFF00u) | (v & 0xFFu);
  CSYNC();
  while (!(USB_CON1 & 0x8000u) && --n) {
  }
  if (!n) {
    uh.sie_to++;
  }
}
static FM1_AUDIO_CODE uint32_t sie_rd(uint32_t r) {
  uint32_t n = 20000;
  if (!(USB_CON0 & 4u)) {
    return 0;
  }
  USB_CON1 = ((r << 8) & 0xFFBF00u) | 0x4000u;
  CSYNC();
  while (!(USB_CON1 & 0x8000u)) {
    if (!--n) {
      uh.sie_to++;
      return 0;
    }
  }
  return USB_CON1 & 0xFFu;
}
#endif
static FM1_AUDIO_CODE uint32_t usb_line(void) { return (USB_CON0 >> 16) & 3u; } /* D+ / D- levels: 0 = nothing */

/* ------------------------------------------------------------------------------------ control (task) --- */
static void wait_ms(uint32_t ms) { fm1_device_delay(ms ? ms : 1u); }

/* CSR0 until the bits wanted: >= 0 the CSR0, < 0 stall / no answer / timeout. Yields while it waits. */
static int csr0_wait(uint32_t want_set, uint32_t want_clr) {
  uint32_t t = fm1_millis(), v, spins = 0;
  for (;;) {
    v = sie_rd(S_CSR0);
    if (v & 0x04u) { /* RxStall */
      sie_wr(S_CSR0, 0);
      return -2;
    }
    if (v & 0x10u) { /* Error: no answer */
      sie_wr(S_CSR0, 0);
      return -1;
    }
    if ((v & want_set) == want_set && !(v & want_clr)) {
      return (int)v;
    }
    if (fm1_millis() - t > 500u) {
      return -3;
    }
    if (++spins > 200u) {
      wait_ms(1); /* (the idle task feeds the watchdog) */
    }
  }
}
static void ep0_send(uint32_t n) {
  CSYNC();
  USB_EP0_ADR = (uint32_t)(uintptr_t)ep0buf;
  USB_EP0_CNT = n;
}
static int setup_stage(uint8_t addr, uint8_t rt, uint8_t rq, uint16_t val, uint16_t idx, uint16_t len) {
  sie_wr(S_FADDR, addr);
  sie_wr(S_INDEX, 0);
  ep0buf[0] = rt, ep0buf[1] = rq;
  ep0buf[2] = (uint8_t)val, ep0buf[3] = (uint8_t)(val >> 8);
  ep0buf[4] = (uint8_t)idx, ep0buf[5] = (uint8_t)(idx >> 8);
  ep0buf[6] = (uint8_t)len, ep0buf[7] = (uint8_t)(len >> 8);
  ep0_send(8);
  sie_wr(S_CSR0, 0x0Au); /* SetupPkt | TxPktRdy */
  return csr0_wait(0, 0x02u);
}
/* a control transfer with an IN data stage or none: bytes read, or < 0 */
static int ctl_in(uint8_t addr, uint8_t rt, uint8_t rq, uint16_t val, uint16_t idx, uint16_t len, uint8_t *out, uint8_t mps) {
  uint32_t got = 0, n, i;
  int r = setup_stage(addr, rt, rq, val, idx, len);
  if (r < 0) {
    return r;
  }
  if (len && (rt & 0x80u)) {
    while (got < len) {
      sie_wr(S_CSR0, 0x20u); /* ReqPkt */
      r = csr0_wait(0x01u, 0);
      if (r < 0) {
        return r;
      }
      n = sie_rd(S_COUNT0);
      n = n > 64u ? 64u : n;
      SSYNC();
      for (i = 0; i < n && got + i < len; i++) {
        out[got + i] = ep0buf[i];
      }
      sie_wr(S_CSR0, 0);
      got += n;
      if (n < mps) {
        break;
      }
    }
    got = got > len ? len : got;
    sie_wr(S_CSR0, 0x42u); /* status: StatusPkt | TxPktRdy (zero-length OUT) */
    r = csr0_wait(0, 0x02u);
  } else {
    sie_wr(S_CSR0, 0x60u); /* status: StatusPkt | ReqPkt (zero-length IN) */
    r = csr0_wait(0x01u, 0);
    if (r >= 0) {
      sie_wr(S_CSR0, 0);
    }
  }
  return r < 0 ? r : (int)got;
}
/* a control transfer with an OUT data stage of len <= 8 bytes (class requests: SET_CUR) */
static int ctl_out(uint8_t addr, uint8_t rt, uint8_t rq, uint16_t val, uint16_t idx, const uint8_t *d, uint16_t len) {
  int r = setup_stage(addr, rt, rq, val, idx, len);
  if (r < 0) {
    return r;
  }
  for (uint32_t i = 0; i < len; i++) {
    ep0buf[i] = d[i];
  }
  ep0_send(len);
  sie_wr(S_CSR0, 0x02u); /* TxPktRdy */
  r = csr0_wait(0, 0x02u);
  if (r < 0) {
    return r;
  }
  sie_wr(S_CSR0, 0x60u); /* status: StatusPkt | ReqPkt */
  r = csr0_wait(0x01u, 0);
  if (r >= 0) {
    sie_wr(S_CSR0, 0);
  }
  return r < 0 ? r : (int)len;
}

/* --------------------------------------------------------------------------- the card's descriptors --- */
static uint32_t rd24(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16; }

/* UAC 2: terminal -> its clock, a selector -> its first input */
#define MAX_ENT 12u
static uint8_t ent_id[MAX_ENT], ent_to[MAX_ENT], ent_kind[MAX_ENT], nent; /* kind 1 terminal, 2 selector, 3 source */
static uint8_t ent_find(uint8_t id, uint8_t kind) {
  for (uint32_t i = 0; i < nent; i++) {
    if (ent_id[i] == id && (!kind || ent_kind[i] == kind)) {
      return (uint8_t)(i + 1);
    }
  }
  return 0;
}
static uint8_t clock_of(uint8_t terminal) {
  uint8_t e = ent_find(terminal, 1), id, k;
  if (!e) {
    return 0;
  }
  id = ent_to[e - 1];
  for (int hop = 0; hop < 4; hop++) {
    if ((k = ent_find(id, 3)) != 0) {
      return id;
    }
    if ((k = ent_find(id, 2)) == 0 && (k = ent_find(id, 4)) == 0) {
      return id; /* unknown entity: use it as it is */
    }
    id = ent_to[k - 1];
  }
  return id;
}

/* the audio streaming alternate settings with an isochronous OUT endpoint, PCM, 1..8 channels */
static void parse_audio(const uint8_t *d, uint32_t len) {
  uint32_t i = 0;
  uint8_t cls = 0, sub = 0, proto = 0, num = 0, alt = 0, as = 0;
  alt_t *c = 0;
  nalts = 0, nent = 0, uh.ac_iface = 0;
  while (i + 2u <= len) {
    uint32_t l = d[i];
    const uint8_t *p = d + i;
    if (l < 2u || i + l > len) {
      break;
    }
    if (p[1] == 4u && l >= 9u) { /* interface */
      if (c && c->ok == 3u && c->ch && c->sub && c->mps && nalts < MAX_ALTS) {
        nalts++;
      }
      c = 0;
      num = p[2], alt = p[3], cls = p[5], sub = p[6], proto = p[7];
      as = cls == 1u && sub == 2u;
      if (cls == 1u && sub == 1u && !uh.ac_iface) {
        uh.ac_iface = num;
      }
      if (as && alt && p[4] && nalts < MAX_ALTS) {
        c = &alts[nalts];
        *c = (alt_t){0};
        c->iface = num, c->alt = alt, c->uac2 = proto == 0x20u;
      }
    } else if (p[1] == 0x24u && cls == 1u && sub == 1u && proto == 0x20u && l >= 5u) { /* UAC 2 control entities */
      if (nent < MAX_ENT) {
        if (p[2] == 2u && l >= 8u) { /* input terminal: bTerminalID .. bCSourceID at 7 */
          ent_id[nent] = p[3], ent_to[nent] = p[7], ent_kind[nent++] = 1;
        } else if (p[2] == 0x0Au) { /* clock source */
          ent_id[nent] = p[3], ent_to[nent] = 0, ent_kind[nent++] = 3;
        } else if (p[2] == 0x0Bu && l >= 6u) { /* clock selector: its first pin */
          ent_id[nent] = p[3], ent_to[nent] = p[5], ent_kind[nent++] = 2;
        } else if (p[2] == 0x0Cu && l >= 5u) { /* clock multiplier: its source */
          ent_id[nent] = p[3], ent_to[nent] = p[4], ent_kind[nent++] = 4;
        }
      }
    } else if (p[1] == 0x24u && c) { /* class-specific AS interface */
      if (p[2] == 1u) { /* AS_GENERAL */
        c->link = p[3];
        if (!c->uac2 && l >= 7u && (p[5] | p[6] << 8) == 1u) {
          c->ok |= 1u; /* PCM */
        } else if (c->uac2 && l >= 11u && p[5] == 1u && (p[6] & 1u)) {
          c->ok |= 1u;
          c->ch = p[10];
        }
      } else if (p[2] == 2u && l >= 6u && p[3] == 1u) { /* FORMAT_TYPE I */
        if (!c->uac2 && l >= 8u) {
          c->ch = p[4], c->sub = p[5], c->bits = p[6], c->nrates = p[7];
          if (!c->nrates && l >= 14u) {
            c->cont = 1, c->rmin = rd24(p + 8), c->rmax = rd24(p + 11);
          }
          for (uint32_t k = 0; k < c->nrates && k < 6u && 8u + 3u * k + 3u <= l; k++) {
            c->rates[k] = rd24(p + 8 + 3 * k);
          }
          c->nrates = c->nrates > 6u ? 6u : c->nrates;
        } else if (c->uac2) {
          c->sub = p[4], c->bits = p[5];
        }
      }
    } else if (p[1] == 5u && l >= 7u && c) { /* endpoint */
      uint8_t ea = p[2], at = p[3];
      if ((at & 3u) == 1u) {
        if (!(ea & 0x80u) && !c->ep) {
          c->ep = ea & 15u, c->attr = at, c->mps = (uint16_t)((p[4] | p[5] << 8) & 0x7FFu), c->interval = p[6];
          c->ok |= 2u;
        } else if ((ea & 0x80u) && ((at >> 4) & 3u) != 2u && !c->fb_ep) {
          c->fb_ep = ea & 15u, c->fb_interval = p[6]; /* explicit feedback (not implicit feedback data) */
        }
      }
    }
    i += l;
  }
  if (c && c->ok == 3u && c->ch && c->sub && c->mps && nalts < MAX_ALTS) {
    nalts++;
  }
  for (uint32_t k = 0; k < nalts; k++) {
    alt_t *a = &alts[k];
    if (a->uac2) {
      a->clock = clock_of(a->link);
    }
    if (a->ch > 8u || a->sub < 2u || a->sub > 4u) {
      a->ok = 0;
    }
  }
}
static int rate_ok(const alt_t *a, uint32_t r) {
  if (a->uac2) {
    return 1; /* asked at the card */
  }
  if (a->cont) {
    return r >= a->rmin && r <= a->rmax;
  }
  for (uint32_t k = 0; k < a->nrates; k++) {
    if (a->rates[k] == r) {
      return 1;
    }
  }
  return 0;
}
static int alt_score(const alt_t *a) { /* the most channels (the outputs to choose from), then 24 bit, then 16 */
  int s = (a->ch > 16u ? 16 : a->ch) * 16;
  s += a->sub == 3u ? 10 : a->sub == 2u ? 8 : 5;
  return s;
}

/* set the alternate setting and the rate; 1 = streaming may start */
static int try_alt(uint8_t addr, uint8_t mps, const alt_t *a, uint32_t r) {
  uint8_t b[4] = {(uint8_t)r, (uint8_t)(r >> 8), (uint8_t)(r >> 16), (uint8_t)(r >> 24)}, g[4];
  uint32_t fsz = (uint32_t)a->ch * a->sub, need = (r + 999u) / 1000u * fsz;
  if (!a->ok || need > a->mps || need > 1023u) {
    return 0;
  }
  if (a->uac2) { /* UAC 2: the clock first (a fixed clock may refuse SET_CUR), then read back */
    if (!a->clock) {
      return 0;
    }
    ctl_out(addr, 0x21, 1, 0x0100, (uint16_t)(a->clock << 8 | uh.ac_iface), b, 4);
    if (ctl_in(addr, 0xA1, 1, 0x0100, (uint16_t)(a->clock << 8 | uh.ac_iface), 4, g, mps) == 4 &&
        (uint32_t)(g[0] | g[1] << 8 | g[2] << 16 | (uint32_t)g[3] << 24) != r) {
      return 0;
    }
  }
  if (ctl_in(addr, 0x01, 11, a->alt, a->iface, 0, 0, mps) < 0) { /* SET_INTERFACE */
    return 0;
  }
  if (!a->uac2 && (a->cont || a->nrates > 1u)) { /* UAC 1: the rate at the endpoint */
    if (ctl_out(addr, 0x22, 1, 0x0100, a->ep, b, 3) < 0) {
      ctl_in(addr, 0x01, 11, 0, a->iface, 0, 0, mps);
      return 0;
    }
  }
  return 1;
}

static uint8_t pick_and_set(uint8_t addr, uint8_t mps) {
  static const uint32_t RATES[2] = {44100u, 48000u};
  uint8_t used[MAX_ALTS] = {0};
  for (uint32_t ri = 0; ri < 2u; ri++) {
    for (uint32_t n = 0; n < nalts; n++) {
      int best = -1, bs = -1;
      for (uint32_t k = 0; k < nalts; k++) {
        if (!used[k] && alts[k].ok && rate_ok(&alts[k], RATES[ri]) && alt_score(&alts[k]) > bs) {
          bs = alt_score(&alts[k]), best = (int)k;
        }
      }
      if (best < 0) {
        break;
      }
      used[best] = 1;
      if (try_alt(addr, mps, &alts[best], RATES[ri])) {
        const alt_t *a = &alts[best];
        uh.ep = a->ep, uh.interval = a->interval ? a->interval : 1u, uh.ch = a->ch, uh.sub = a->sub;
        uh.bits = a->bits, uh.uac2 = a->uac2, uh.sync = (a->attr >> 2) & 3u, uh.rate = RATES[ri];
        uh.fb_ep = uh.sync == 1u ? a->fb_ep : 0, uh.fb_interval = a->fb_interval ? a->fb_interval : 1u;
        uh.fsz = (uint8_t)(a->ch * a->sub);
        uh.nmax = (uint8_t)(a->mps / uh.fsz > 64u ? 64u : a->mps / uh.fsz);
        return 1;
      }
    }
    for (uint32_t k = 0; k < MAX_ALTS; k++) {
      used[k] = 0;
    }
  }
  return 0;
}

/* ------------------------------------------------------------------------------------- enumeration --- */
static void name_read(uint8_t addr, uint8_t mps, uint8_t iprod) {
  uint8_t b[2 + 62];
  uint16_t lang = 0x0409u;
  int r, n = 0;
  uh.name[0] = 0;
  if (!iprod) {
    return;
  }
  if (ctl_in(addr, 0x80, 6, 0x0300, 0, 4, b, mps) >= 4 && b[1] == 3u) {
    lang = (uint16_t)(b[2] | b[3] << 8);
  }
  r = ctl_in(addr, 0x80, 6, (uint16_t)(0x0300u | iprod), lang, sizeof b, b, mps);
  if (r < 2 || b[1] != 3u) {
    return;
  }
  r = r > b[0] ? b[0] : r;
  for (int i = 2; i + 1 < r && n < 31; i += 2) {
    uint32_t ch = (uint32_t)(b[i] | b[i + 1] << 8);
    if (ch >= 0x20u) {
      uh.name[n++] = ch < 0x7Fu ? (char)ch : '?';
    }
  }
  while (n && uh.name[n - 1] == ' ') {
    n--;
  }
  uh.name[n] = 0;
}

static int hub_probe(uint8_t addr, uint8_t mps, uint8_t cfgval, uint8_t depth, uint8_t parent, uint8_t pport);

/* the device at address 0 (just reset): an address, its configuration, and if it plays audio the stream's setup.
 * depth: hubs above it; parent / pport: the hub and port it is on (0xFF: the FM-1's port).
 * 1 = a card set up, 0 = no (a hub too deep, a device that fails, one without audio out) */
static int probe(uint8_t depth, uint8_t parent, uint8_t pport) {
  uint8_t d[18], mps, cls, addr;
  uint32_t total;
  int r;
  if (uh.next_addr > 120u) { /* addresses used up by hot-plugging: start over from the port */
    uh.fault = 1;
    return 0;
  }
  addr = uh.next_addr++;
  uh.diag_depth = depth, uh.diag_port = pport;
  uh.vid = 0, uh.pid = 0; /* (not the device before's, if this one stays silent) */
  r = ctl_in(0, 0x80, 6, 0x0100, 0, 8, d, 8);
  if (r < 8) {
    fail(MV_UD_NOANSWER);
    return 0;
  }
  if (!depth) {
    uh.answered = 1;
  }
  mps = d[7] == 16u || d[7] == 32u || d[7] == 64u ? d[7] : 8u;
  cls = d[4];
  if (ctl_in(0, 0x00, 5, addr, 0, 0, 0, mps) < 0) { /* SET_ADDRESS */
    fail(MV_UD_ADDRESS);
    return 0;
  }
  wait_ms(10);
  if (ctl_in(addr, 0x80, 6, 0x0100, 0, 18, d, mps) < 18) {
    d[15] = 0;
  } else {
    uh.vid = (uint16_t)(d[8] | d[9] << 8), uh.pid = (uint16_t)(d[10] | d[11] << 8);
  }
  r = ctl_in(addr, 0x80, 6, 0x0200, 0, 9, cfgd, mps);
  if (r < 9) {
    fail(MV_UD_CONFIG);
    return 0;
  }
  total = (uint32_t)(cfgd[2] | cfgd[3] << 8);
  total = total > sizeof cfgd ? sizeof cfgd : total;
  if (total > 9u) {
    r = ctl_in(addr, 0x80, 6, 0x0200, 0, (uint16_t)total, cfgd, mps);
    if (r < 9) {
      fail(MV_UD_CONFIG);
      return 0;
    }
    total = (uint32_t)r;
  }
  if (cls == 9u) { /* a hub */
    if (depth >= HUB_LEVELS) {
      fail(MV_UD_DEEP);
      return 0;
    }
    uh.state = MV_UH_HUB;
    return hub_probe(addr, mps, cfgd[5], depth, parent, pport);
  }
  name_read(addr, mps, d[15]); /* (also for a device without audio: the page says which one it was) */
  parse_audio(cfgd, total);
  if (!nalts) {
    fail(MV_UD_NOAUDIO);
    return 0;
  }
  if (ctl_in(addr, 0x00, 9, cfgd[5], 0, 0, 0, mps) < 0) { /* SET_CONFIGURATION */
    fail(MV_UD_SETCONFIG);
    return 0;
  }
  if (!pick_and_set(addr, mps)) {
    fail(MV_UD_FORMAT);
    return 0;
  }
  uh.dev = addr, uh.dev_h = parent, uh.dev_p = pport;
  return 1;
}

static void hub_drop(uint8_t h) { /* a hub gone: it and every hub behind it */
  hubs[h].ports = 0;
  for (uint8_t k = 0; k < MAX_HUBS; k++) {
    if (hubs[k].ports && hubs[k].parent == h) {
      hub_drop(k);
    }
  }
}
static void hub_drop_port(uint8_t h, uint8_t p) { /* what was on port p of hub h (it is probed anew) */
  for (uint8_t k = 0; k < MAX_HUBS; k++) {
    if (hubs[k].ports && hubs[k].parent == h && hubs[k].pport == p) {
      hub_drop(k);
    }
  }
}
static uint8_t hubs_live(void) {
  uint8_t n = 0;
  for (uint8_t k = 0; k < MAX_HUBS; k++) {
    n = (uint8_t)(n + (hubs[k].ports ? 1u : 0u));
  }
  return n;
}
/* port p of hub h: status in b; a connection change is acknowledged. 0 = the hub does not answer (it is dropped) */
static int hub_status(uint8_t h, uint8_t p, uint8_t *b) {
  uint8_t a = hubs[h].addr, m = hubs[h].mps;
  if (ctl_in(a, 0xA3, 0, 0, p, 4, b, m) < 4 || ((b[2] & 1u) && ctl_in(a, 0x23, 1, 16, p, 0, 0, m) < 0)) {
    hub_drop(h);
    return 0;
  }
  return 1;
}
static int port_reset(uint8_t h, uint8_t p, uint32_t recovery) { /* 1 = the port is enabled after its reset */
  uint8_t b[4], addr = hubs[h].addr, mps = hubs[h].mps;
  uint32_t t;
  if (ctl_in(addr, 0x23, 3, 4, p, 0, 0, mps) < 0) { /* SET_FEATURE(PORT_RESET) */
    fail(MV_UD_RESET);
    return 0;
  }
  t = fm1_millis();
  for (;;) {
    if (ctl_in(addr, 0xA3, 0, 0, p, 4, b, mps) >= 4 && (b[2] & 0x10u)) {
      break;
    }
    if (fm1_millis() - t > 500u) {
      fail(MV_UD_RESET);
      return 0;
    }
    wait_ms(10);
  }
  ctl_in(addr, 0x23, 1, 20, p, 0, 0, mps); /* CLEAR_FEATURE(C_PORT_RESET) */
  if (ctl_in(addr, 0xA3, 0, 0, p, 4, b, mps) < 4 || !(b[0] & 0x02u)) {
    fail(MV_UD_PORTOFF);
    return 0;
  }
  wait_ms(recovery);
  return 1;
}
static int hub_port_probe(uint8_t h, uint8_t p, uint32_t st, uint8_t depth) {
  static const uint16_t RECOVERY[3] = {20, 100, 300}; /* (some devices take long to wake after the reset) */
  hub_drop_port(h, p);
  hubs[h].fail &= (uint8_t)~(1u << p);
  if (!(st & 0x0001u)) { /* nothing there */
    return 0;
  }
  uh.diag_depth = depth, uh.diag_port = p;
  if (st & 0x0200u) { /* low speed: no sound card */
    fail(MV_UD_LOWSPEED);
    return 0;
  }
  uh.diag = 0; /* (what an earlier device failed at is not this one's) */
  for (uint32_t k = 0; k < 3u; k++) {
    if (!port_reset(h, p, RECOVERY[k])) {
      continue;
    }
    if (probe(depth, h, p)) {
      return 1;
    }
    for (uint8_t k = 0; k < MAX_HUBS; k++) {
      if (hubs[k].ports && hubs[k].parent == h && hubs[k].pport == p) {
        return 0; /* a hub, set up: what is behind it is its own business */
      }
    }
    /* given up: its port off (CLEAR_FEATURE(PORT_ENABLE)). It may still sit at address 0, and the next port's
     * reset would put a second device there. */
    ctl_in(hubs[h].addr, 0x23, 1, 1, p, 0, 0, hubs[h].mps);
    if (uh.diag >= MV_UD_NOAUDIO || uh.fault) { /* it answered: no use trying again */
      return 0;
    }
  }
  hubs[h].fail |= (uint8_t)(1u << p); /* silent: tried again later */
  return 0;
}
static int hub_probe(uint8_t addr, uint8_t mps, uint8_t cfgval, uint8_t depth, uint8_t parent, uint8_t pport) {
  uint8_t b[16], ports, p, h;
  uint32_t good;
  if (ctl_in(addr, 0x00, 9, cfgval, 0, 0, 0, mps) < 0) {
    fail(MV_UD_SETCONFIG);
    return 0;
  }
  if (ctl_in(addr, 0xA0, 6, 0x2900, 0, 9, b, mps) < 7) {
    fail(MV_UD_CONFIG);
    return 0;
  }
  for (h = 0; h < MAX_HUBS && hubs[h].ports; h++) {
  }
  if (h == MAX_HUBS) {
    fail(MV_UD_DEEP);
    return 0;
  }
  ports = b[2] > 7u ? 7u : b[2];
  ports = ports ? ports : 1u;
  good = (uint32_t)b[5] * 2u;
  for (p = 1; p <= ports; p++) {
    ctl_in(addr, 0x23, 3, 8, p, 0, 0, mps); /* SET_FEATURE(PORT_POWER) */
  }
  wait_ms((good < 100u ? 100u : good) + 100u);
  hubs[h].addr = addr, hubs[h].mps = mps, hubs[h].ports = ports, hubs[h].parent = parent, hubs[h].pport = pport;
  uh.poll_ms = fm1_millis();
  for (p = 1; p <= ports; p++) {
    if (!hub_status(h, p, b)) {
      fail(MV_UD_NOANSWER); /* (the hub itself went silent) */
      return 0;
    }
    if (hub_port_probe(h, p, (uint32_t)(b[0] | b[1] << 8), (uint8_t)(depth + 1u))) {
      return 1;
    }
  }
  return 0;
}
/* the hubs' ports one after the other, one every call: 1 = a card was found and set up */
static int hub_poll(void) {
  uint8_t b[4], h = uh.poll_h, p = uh.poll_p, depth = 1;
  for (uint8_t n = 0; n < MAX_HUBS && !hubs[h].ports; n++) {
    h = (uint8_t)((h + 1u) % MAX_HUBS), p = 1;
  }
  if (!hubs[h].ports) {
    return 0;
  }
  p = p >= 1u && p <= hubs[h].ports ? p : 1u;
  uh.poll_h = p == hubs[h].ports ? (uint8_t)((h + 1u) % MAX_HUBS) : h;
  uh.poll_p = p == hubs[h].ports ? 1u : (uint8_t)(p + 1u);
  for (uint8_t k = h; hubs[k].parent != 0xFFu && depth < HUB_LEVELS; k = hubs[k].parent) {
    depth++;
  }
  if (!hub_status(h, p, b)) {
    return 0;
  }
  if (!(b[2] & 1u) && (hubs[h].fail & (1u << p)) && (b[0] & 1u) && uh.retries < 5u &&
      (int32_t)(fm1_millis() - uh.again_ms) >= 0) { /* a device there that did not answer: again */
    uh.retries++;
    uh.again_ms = fm1_millis() + 2000u;
    b[2] |= 1u;
  }
  if (b[2] & 1u) { /* something came or went */
    hub_drop_port(h, p);
    if ((b[0] & 1u) && !(b[1] & 2u)) {
      wait_ms(100);
      uh.state = MV_UH_ENUM;
      if (hub_status(h, p, b) && hub_port_probe(h, p, (uint32_t)(b[0] | b[1] << 8), depth)) {
        return 1;
      }
      uh.state = hubs_live() ? MV_UH_HUB : MV_UH_NOAUDIO;
    }
  }
  return 0;
}

/* ------------------------------------------------------------------------------------------ stream --- */
static void stream_start(void) {
  uh.run = 0;
  publish();
  rb_r = rb_w;
  uh.frac = 0, uh.out_acc = 0, uh.fb_q16 = 0, uh.primed = 0, uh.stuck = 0, uh.idle = 0, uh.tog = 0;
  uh.out_q16 = (uint32_t)(((uint64_t)uh.rate << 16) / 1000u);
  uh.step_nom = (int32_t)(((uint64_t)44118u << 20) / uh.rate); /* the FM-1's ~44118 Hz to the card's rate */
  uh.step = uh.step_nom;
  /* A card may run at the other rate than it was set to (a UAC 2 clock that ignores SET_CUR and cannot be read):
   * 44.1 kHz data played at 48 kHz is too high and crackles. Its feedback tells: then the stream follows. */
  uh.rate2 = uh.rate == 44100u ? 48000u : 44100u, uh.fb_off = 0;
  if (!uh.fb_ep || (uh.rate2 + 999u) / 1000u > uh.nmax) {
    uh.rate2 = 0;
  }
  uh.q2 = (uint32_t)(((uint64_t)uh.rate2 << 16) / 1000u);
  uh.step2 = uh.rate2 ? (int32_t)(((uint64_t)44118u << 20) / uh.rate2) : 0;
  uh.target = 192u; /* ~4.4 ms: a 128-frame block arrives at once, a packet takes 44..49 */
  uh.fill_f = (int32_t)(uh.target << 8), uh.integ = 0;
  for (uint32_t k = 0; k < 29u; k++) {
    uh.box[k] = (uint16_t)uh.target;
  }
  uh.box_i = 0, uh.box_sum = (int32_t)(uh.target * 29u);
  sie_wr(S_FADDR, uh.dev);
  sie_wr(S_INDEX, EP_TX);
  USB_EP4_TADR = (uint32_t)(uintptr_t)txbuf[0];
  sie_wr(S_TXMAXP, 0xFF);
  sie_wr(S_TXCSR1, 0x48); /* ClrDataTog | FlushFIFO */
  sie_wr(S_TXCSR2, uh.variant ? 0x60u : 0x20u); /* MODE: TX (variant 1: with the device side's ISO bit too) */
  sie_wr(S_TXTYPE, 1u << 4 | uh.ep); /* isochronous */
  sie_wr(S_TXINTERVAL, uh.interval);
  if (uh.fb_ep) {
    sie_wr(S_INDEX, EP_FB);
    USB_EP_RADR(EP_FB) = (uint32_t)(uintptr_t)fbbuf;
    sie_wr(S_RXMAXP, 0xFF);
    sie_wr(S_RXCSR1, 0x90); /* clear data toggle, flush */
    sie_wr(S_RXCSR2, uh.variant ? 0x40u : 0u);
    sie_wr(S_RXTYPE, 1u << 4 | uh.fb_ep);
    sie_wr(S_RXINTERVAL, uh.fb_interval);
    sie_wr(S_RXCSR1, 0x20u); /* ReqPkt */
  }
  USB_CON0 &= ~(0x1Fu << 19); /* every endpoint on */
  uh.last_frame = (uint8_t)sie_rd(S_FRAME1);
  uh.fault = 0, uh.gone = 0;
  uh.diag = 0, uh.r_diag = 0; /* (a card plays: what an earlier device failed at is history) */
  uh.state = MV_UH_RUN;
  publish();
  uh.run = 1;
}

/* ---------------------------------------------------------------------------------- the port: host --- */
static void host_up(void) {
  USB_CON0 = 0; /* the library's device: off, its interrupt with it (no SIEIE) */
  USB_CON1 = 0;
  USB_IO_CON0 = 0x0Cu;
  wait_ms(25);
  USB_EP0_ADR = (uint32_t)(uintptr_t)ep0buf;
  for (uint32_t n = 1; n <= 3u; n++) {
    USB_EP_RADR(n) = (uint32_t)(uintptr_t)ep0buf;
  }
  USB_EP4_RADR = (uint32_t)(uintptr_t)ep0buf;
  USB_IO_CON0 = 0;
  USB_IO_CON0 |= (1u << 10) | (1u << 9) | (1u << 5) | (1u << 4); /* D+/D- digital in, pull-downs (host) */
  USB_IO_CON0 &= ~((1u << 11) | (1u << 8));
  USB_CON0 |= 0x25u; /* PHY_ON | USB_NRST | VBUS (valid; nothing drives 5 V) */
  wait_ms(25);
  sie_wr(S_INTRUSBE, 0);
  sie_wr(S_INTRTX1E, 0);
  sie_wr(S_INTRTX2E, 0);
  sie_wr(S_INTRRX1E, 0);
  sie_wr(S_INTRRX2E, 0);
  USB_CON0 &= ~(0x1Fu << 19);
  sie_wr(S_FADDR, 0);
  sie_wr(S_DEVCTL, 0x03u); /* session + host request */
  uh.seen = 0, uh.line_idle = 0;
  for (uint32_t k = 0; k < MAX_HUBS; k++) {
    hubs[k].ports = 0;
  }
}

static void connect(void) {
  int ok = 0;
  if (sie_rd(S_DEVCTL) & 0x20u) { /* low speed: no sound card */
    uh.state = MV_UH_LOWSPEED;
    uh.tried = 1;
    return;
  }
  uh.state = MV_UH_ENUM;
  uh.name[0] = 0;
  uh.diag = 0, uh.r_diag = 0, uh.retries = 0, uh.vid = 0, uh.pid = 0;
  for (uint32_t t = 0; t < 4u; t++) { /* 50 ms reset, then a recovery that grows for slow devices */
    sie_wr(S_POWER, 0x08u);
    wait_ms(50);
    sie_wr(S_POWER, 0);
    wait_ms(100u << t);
    uh.next_addr = 1;
    uh.answered = 0;
    for (uint32_t k = 0; k < MAX_HUBS; k++) {
      hubs[k].ports = 0;
    }
    if ((ok = probe(0, 0xFFu, 0)) || uh.answered) {
      break;
    }
  }
  if (ok) {
    stream_start();
    uh.tried = 0;
  } else {
    uh.state = hubs_live() ? MV_UH_HUB : MV_UH_NOAUDIO;
    uh.tried = 1;
  }
}

/* ------------------------------------------------------------------------------------ control task --- */
void mv_usbh_enable(int on) {
  if (on && fm1_device_usb_connected()) {
    uh.state = MV_UH_PC; /* a computer has the port: unplug it first */
    return;
  }
  uh.want = on ? 1u : 0u;
}
void mv_usbh_reconnect(void) {
  if (uh.on) {
    uh.fault = 1;
  }
}
int mv_usbh_active(void) { return uh.on; }
int mv_usbh_playing(void) { return uh.run; }
void mv_usbh_output(int pair) { uh.pair = pair < 0 || pair > 15 ? MV_UH_ALL : (uint8_t)pair; }

void mv_usbh_task(void) {
  uint32_t now = fm1_millis();
  if (uh.want && !uh.on) {
    uh.on = 1;
    uh.variant = 0;
    host_up();
    uh.state = MV_UH_WAIT;
    uh.retry_ms = now;
    return;
  }
  if (!uh.on) {
    return;
  }
  if (uh.fault) { /* the ISR gave up (unplugged, no progress), or a reconnect was asked */
    uh.run = 0;
    publish();
    uh.fault = 0, uh.gone = 0;
    host_up();
    uh.state = MV_UH_WAIT;
    uh.tried = 0;
    uh.retry_ms = now + 500u;
    return;
  }
  if (uh.run) {
    return;
  }
  if (uh.gone) { /* the card left its hub (port_gone, the ISR stopped): the stream off, the hubs' ports watched again */
    uh.gone = 0;
    sie_wr(S_INDEX, EP_TX);
    sie_wr(S_TXCSR1, 0x08u); /* flush */
    if (uh.fb_ep) {
      sie_wr(S_INDEX, EP_FB);
      sie_wr(S_RXCSR1, 0x10u); /* no ReqPkt, flush */
    }
    hubs[uh.dev_h].fail |= (uint8_t)(1u << uh.dev_p); /* (still there but its port off: probed again) */
    uh.retries = 0, uh.again_ms = now + 500u;
    uh.poll_h = uh.dev_h, uh.poll_p = uh.dev_p, uh.poll_ms = now;
    uh.tried = 1;
    uh.state = MV_UH_HUB;
    return;
  }
  if ((int32_t)(now - uh.t_ms) < 20 || (int32_t)(now - uh.retry_ms) < 0) {
    return;
  }
  uh.t_ms = now;
  if (!usb_line()) {
    uh.seen = 0;
    if (uh.line_idle < 5u) {
      uh.line_idle++;
    }
    if (uh.line_idle >= 5u) {
      uh.tried = 0;
      for (uint32_t k = 0; k < MAX_HUBS; k++) {
        hubs[k].ports = 0;
      }
      uh.state = MV_UH_WAIT;
    }
    return;
  }
  uh.line_idle = 0;
  if (uh.tried) { /* hubs with no card yet: watch their ports */
    if (hubs_live() && now - uh.poll_ms >= 50u) {
      uh.poll_ms = now;
      if (hub_poll()) {
        stream_start();
        uh.tried = 0;
      }
    }
    return;
  }
  if (uh.seen < 5u) { /* 100 ms of a steady line */
    uh.seen++;
    return;
  }
  uh.seen = 0;
  connect();
}

void mv_usbh_info(struct mv_usbh_info *i) {
  i->state = uh.on ? uh.state : (uh.state == MV_UH_PC ? MV_UH_PC : MV_UH_OFF);
  i->uac = uh.uac2 ? 2 : 1, i->bits = uh.bits, i->ch = uh.ch, i->sync = uh.sync, i->variant = uh.variant;
  i->feedback = uh.fb_ep != 0;
  i->rate = uh.rate;
  for (int k = 0; k < 32; k++) {
    i->name[k] = uh.name[k];
  }
  i->pkts = uh.pkts, i->under = uh.under, i->over = uh.over, i->fbn = uh.fbn, i->errs = uh.errs;
  i->fill = (uint16_t)(uh.fill_f >> 8), i->target = (uint16_t)uh.target;
  i->ppm = uh.step_nom ? (int32_t)(((int64_t)(uh.step - uh.step_nom) * 1000000) / uh.step_nom) : 0;
  i->fb_q16 = uh.fb_q16;
  i->hubs = hubs_live();
  i->diag = uh.r_diag, i->diag_depth = uh.r_depth, i->diag_port = uh.r_port;
  i->vid = uh.r_diag ? uh.r_vid : uh.vid, i->pid = uh.r_diag ? uh.r_pid : uh.pid;
}

/* --------------------------------------------------------------------------------- audio interrupt --- */
void mv_usbh_push(const int32_t *q23) { /* 128 frames, L R */
  uint32_t w = rb_w, r = rb_r;
  if (!uh.run) {
    return;
  }
  if (w - r > RB - MV_BLOCK - 8u) {
    uh.over++;
    return; /* the reader stalled: this block goes */
  }
  for (uint32_t i = 0; i < MV_BLOCK; i++) {
    uint32_t k = ((w + i) & (RB - 1u)) * 2u;
    rb[k] = q23[2 * i], rb[k + 1] = q23[2 * i + 1];
  }
  CSYNC();
  rb_w = w + MV_BLOCK;
}

/* --------------------------------------------------------------------------------- panel interrupt --- */
static FM1_AUDIO_CODE int32_t sat23(int32_t v) { return v > 8388607 ? 8388607 : v < -8388608 ? -8388608 : v; }
static FM1_AUDIO_CODE int32_t mul16(int32_t a, uint32_t t) { return (int32_t)(((int64_t)a * (int32_t)t) >> 16); } /* t < 65536: a 32 x 32 multiply */

/* n output frames of the card's format into buf; frames it read from the ring */
static FM1_AUDIO_CODE uint32_t render(uint8_t *buf, uint32_t n) {
  uint32_t r = rb_r, frac = uh.frac, avail = rb_w - r, out = 0;
  uint32_t fsz = uh.fsz, sub = uh.sub, ch = uh.ch, pair = uh.pair;
  int32_t step = uh.step;
  if (pair != MV_UH_ALL && pair * 2u + 1u >= ch + 1u) { /* a pair the card does not have: the first */
    pair = 0;
  }
  if (!uh.primed) {
    if (avail >= uh.target) {
      uh.primed = 1;
      uh.frac = 0;
      frac = 0;
      uh.fill_f = (int32_t)(avail << 8);
    }
  }
  for (uint32_t f = 0; f < n; f++) {
    int32_t s[2] = {0, 0};
    if (uh.primed) {
      if (avail < 4u) {
        uh.under++;
        uh.primed = 0; /* wait for the ring to fill again */
      } else {
        uint32_t t = frac >> 4; /* Q16 */
        for (uint32_t c = 0; c < 2u; c++) {
          int32_t xm = rb[((r - 1u) & (RB - 1u)) * 2u + c], x0 = rb[(r & (RB - 1u)) * 2u + c];
          int32_t x1 = rb[((r + 1u) & (RB - 1u)) * 2u + c], x2 = rb[((r + 2u) & (RB - 1u)) * 2u + c];
          xm >>= 1, x0 >>= 1, x1 >>= 1, x2 >>= 1; /* (headroom for the polynomial: Q22) */
          int32_t c1 = (x1 - xm) >> 1;
          int32_t c2 = xm - x0 - x0 - (x0 >> 1) + x1 + x1 - (x2 >> 1);
          int32_t c3 = ((x2 - xm) >> 1) + x0 + (x0 >> 1) - x1 - (x1 >> 1);
          int32_t y = mul16(mul16(mul16(c3, t) + c2, t) + c1, t) + x0;
          s[c] = sat23(y * 2);
        }
        frac += (uint32_t)step; /* Q20 */
        r += frac >> 20;
        avail -= frac >> 20;
        frac &= 0xFFFFFu;
      }
    }
    if (ch == 1u) {
      s[0] = (s[0] >> 1) + (s[1] >> 1);
    }
    for (uint32_t c = 0; c < ch; c++) {
      int32_t v = ch == 1u ? s[0] : (pair == MV_UH_ALL || c >> 1 == pair) ? s[c & 1u] : 0;
      uint8_t *p = buf + out + c * sub;
      if (sub == 2u) {
        v = (v + 128) >> 8;
        v = v > 32767 ? 32767 : v;
        p[0] = (uint8_t)v, p[1] = (uint8_t)(v >> 8);
      } else if (sub == 3u) {
        p[0] = (uint8_t)v, p[1] = (uint8_t)(v >> 8), p[2] = (uint8_t)(v >> 16);
      } else {
        p[0] = 0, p[1] = (uint8_t)v, p[2] = (uint8_t)(v >> 8), p[3] = (uint8_t)(v >> 16);
      }
    }
    out += fsz;
  }
  rb_r = r; /* (unchanged while it waits to fill) */
  uh.frac = frac;
  return out;
}

/* the fill's PI loop, once a packet (a millisecond). The ring fills in steps of 128 frames every 2.9 ms and empties
 * by 44..49 a millisecond: sampled each millisecond its sawtooth aliases (34 Hz, 6 Hz ...). A 29 ms average spans
 * 10.0 blocks and takes it out; a slow low-pass and a slow loop keep what is left far below the signal. */
static FM1_AUDIO_CODE void control(void) {
  int32_t fill = (int32_t)(rb_w - rb_r), err;
  if (!uh.primed) {
    return;
  }
  fill = fill < 0 ? 0 : fill > 2047 ? 2047 : fill;
  uh.box_sum += fill - uh.box[uh.box_i];
  uh.box[uh.box_i] = (uint16_t)fill;
  uh.box_i = uh.box_i == 28u ? 0u : (uint8_t)(uh.box_i + 1u);
  fill = (uh.box_sum * 2260) >> 8; /* the mean, Q8 (x 256 / 29 without a divide: RAM code calls no helpers) */
  uh.fill_f += (fill - uh.fill_f) >> UH_LPF;
  err = uh.fill_f - (int32_t)(uh.target << 8); /* Q8 frames; > 0: too full, read faster */
  uh.integ += err >> 4;
  uh.integ = uh.integ > (1 << 29) ? (1 << 29) : uh.integ < -(1 << 29) ? -(1 << 29) : uh.integ;
  int32_t corr = (err >> UH_P) + (uh.integ >> UH_I), lim = uh.step_nom >> 6; /* +-1.5 % at most */
  corr = corr > lim ? lim : corr < -lim ? -lim : corr;
  uh.step = uh.step_nom + corr;
}

/* A card behind a hub that is unplugged: the FM-1's port still sees the hub, and an isochronous OUT has no
 * handshake. So the card's port is asked at its hub (GET_STATUS, as hub_status) every 256 packets. The SIE has one
 * function address and one index for all endpoints, and the ISR owns them while the stream runs: the task cannot
 * ask. It is done here, in one go, in the gap of a frame: the last packet has left, the next is not loaded yet
 * (three short transactions, ~0.1 ms on the bus), then the address is the card's again and the packet follows.
 * No packet is skipped. A hub that does not finish before the next frame is left alone until the next time. */
static FM1_AUDIO_CODE int isr_csr0(uint32_t set, uint32_t clr, uint32_t frame) { /* 0 ok, -1 no answer, -2, -3 */
  for (uint32_t n = 0; n < 2000u; n++) {
    uint32_t v = sie_rd(S_CSR0);
    if (v & 0x14u) { /* RxStall, Error */
      sie_wr(S_CSR0, 0);
      return (v & 0x10u) ? -1 : -2;
    }
    if ((v & set) == set && !(v & clr)) {
      return 0;
    }
    if (sie_rd(S_FRAME1) != frame) {
      break;
    }
  }
  sie_wr(S_CSR0, 0);
  return -3;
}
static FM1_AUDIO_CODE int port_gone(uint32_t frame) { /* 1 = the hub is silent, or its port lost the card */
  uint32_t st = 3u; /* connected, enabled, no change: also when the hub was too slow */
  int r;
  sie_wr(S_FADDR, hubs[uh.dev_h].addr);
  sie_wr(S_INDEX, 0);
  ep0buf[0] = 0xA3, ep0buf[1] = 0, ep0buf[2] = 0, ep0buf[3] = 0;
  ep0buf[4] = uh.dev_p, ep0buf[5] = 0, ep0buf[6] = 4, ep0buf[7] = 0;
  CSYNC();
  USB_EP0_ADR = (uint32_t)(uintptr_t)ep0buf;
  USB_EP0_CNT = 8;
  sie_wr(S_CSR0, 0x0Au); /* SetupPkt | TxPktRdy */
  r = isr_csr0(0, 0x02u, frame);
  if (!r) {
    sie_wr(S_CSR0, 0x20u); /* ReqPkt */
    r = isr_csr0(0x01u, 0, frame);
  }
  if (!r) {
    if (sie_rd(S_COUNT0) >= 4u) {
      SSYNC();
      st = (ep0buf[0] & 3u) | (ep0buf[2] & 1u) << 2; /* connection, enable, connection change */
    }
    sie_wr(S_CSR0, 0);
    sie_wr(S_CSR0, 0x42u); /* status: StatusPkt | TxPktRdy */
    isr_csr0(0, 0x02u, frame);
  }
  sie_wr(S_FADDR, uh.dev);
  sie_wr(S_INDEX, EP_TX);
  return r == -1 || st != 3u;
}

FM1_AUDIO_CODE void mv_usbh_isr(void) {
  uint32_t csr, frame, n;
  if (!uh.run) {
    return;
  }
  if (++uh.div & 1u) {
    return; /* 5 kHz */
  }
  if (!usb_line()) { /* unplugged: 8 ms of an idle line */
    if (++uh.idle >= 40u) {
      uh.run = 0;
      uh.fault = 1;
    }
    return;
  }
  uh.idle = 0;
  frame = sie_rd(S_FRAME1);
  sie_wr(S_INDEX, EP_TX);
  csr = sie_rd(S_TXCSR1);
  if (!(csr & 0x01u) && frame != uh.last_frame) { /* the last packet went, and a new frame began */
    uint8_t *b = txbuf[uh.tog];
    uint32_t q = uh.fb_q16 ? uh.fb_q16 : uh.out_q16;
    if (uh.dev_h != 0xFFu && !(uh.pkts & 0xFFu) && port_gone(frame)) {
      uh.run = 0;
      uh.gone = 1;
      return;
    }
    uh.last_frame = (uint8_t)frame;
    uh.out_acc += q;
    n = uh.out_acc >> 16;
    uh.out_acc &= 0xFFFFu;
    n = n > uh.nmax ? uh.nmax : n;
    n = render(b, n);
    control();
    CSYNC();
    USB_EP4_TADR = (uint32_t)(uintptr_t)b;
    USB_EP4_CNT = n;
    CSYNC();
    sie_wr(S_TXCSR1, 0x01u); /* TxPktRdy */
    uh.tog ^= 1u;
    uh.pkts++;
    uh.stuck = 0;
    if (csr & 0x04u) {
      uh.errs++;
    }
  } else if ((csr & 0x01u) && ++uh.stuck > 100u) { /* 20 ms and the packet never left: the other ISO setting */
    uh.stuck = 0;
    uh.variant ^= 1u;
    uh.variants++;
    sie_wr(S_TXCSR1, 0x08u); /* flush */
    sie_wr(S_TXCSR2, uh.variant ? 0x60u : 0x20u);
  }
  if (uh.fb_ep) {
    sie_wr(S_INDEX, EP_FB);
    csr = sie_rd(S_RXCSR1);
    if (csr & 0x01u) {
      uint32_t cnt = sie_rd(S_RXCOUNT1), v = 0, q;
      SSYNC();
      if (cnt >= 3u) {
        v = (uint32_t)fbbuf[0] | (uint32_t)fbbuf[1] << 8 | (uint32_t)fbbuf[2] << 16;
        q = cnt >= 4u ? (v | (uint32_t)fbbuf[3] << 24) : v << 2; /* 16.16 (some cards) or 10.14 -> Q16 */
        if (q > uh.out_q16 - (uh.out_q16 >> 6) && q < uh.out_q16 + (uh.out_q16 >> 6)) {
          uh.fb_q16 = q;
          uh.fbn++;
          uh.fb_off = 0;
        } else if (uh.rate2 && q > uh.q2 - (uh.q2 >> 6) && q < uh.q2 + (uh.q2 >> 6)) {
          if (++uh.fb_off >= 32u) { /* the card runs at the other rate: follow it */
            uint32_t r = uh.rate, o = uh.out_q16;
            int32_t st = uh.step_nom;
            uh.rate = uh.rate2, uh.out_q16 = uh.q2, uh.step_nom = uh.step2;
            uh.rate2 = r, uh.q2 = o, uh.step2 = st;
            uh.step = uh.step_nom, uh.integ = 0, uh.fb_q16 = q, uh.fb_off = 0;
          }
        } else {
          uh.fb_off = 0;
        }
      }
      sie_wr(S_RXCSR1, 0x10u);
      sie_wr(S_RXCSR1, 0x20u);
    } else if (csr & 0x0Cu) {
      sie_wr(S_RXCSR1, 0x20u);
    } else if (!(csr & 0x20u)) {
      sie_wr(S_RXCSR1, 0x20u);
    }
  }
}

#ifndef USBH_TEST
/* ------------------------------------------------------------------------- restart (felucca-bsp fm1_sys.h) --- */
#define P33_CON R32(0x13E08u)
#define P33_DAT R32(0x13E0Cu)
static uint8_t p33_xfer(uint8_t b) {
  uint32_t n = 100000u;
  P33_DAT = b;
  P33_CON |= 1u << 4;
  (void)P33_CON;
  while ((P33_CON & (1u << 1)) && --n) {
  }
  return (uint8_t)P33_DAT;
}
void mv_reboot(void) {
  __asm__ volatile("cli");
  USB_CON0 = 0; /* the port lets go before the restart */
  USB_IO_CON0 = 0x0Cu;
  /* (the second core, if the library runs one, is reset with the chip) */
  P33_CON &= ~(1u << 8);
  P33_CON |= 1u << 0;
  p33_xfer((uint8_t)((1u << 5) | ((0xA0u >> 8) & 3u))); /* OR into P3_PR_PWR (0xA0) */
  p33_xfer((uint8_t)0xA0u);
  p33_xfer(0x10u); /* bit 4: chip reset */
  P33_CON &= ~((1u << 0) | (1u << 8));
  for (;;) {
  }
}
#endif
