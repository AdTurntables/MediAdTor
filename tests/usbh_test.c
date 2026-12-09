/* SPDX-License-Identifier: MPL-2.0 */
/* The USB sound card host (platform/mvave/usbh.c) on the PC, against a model of the SIE, a hub and two cards:
 *   A  UAC 1, adaptive, 16 and 24 bit, 44.1 / 48 kHz (a CM108-like dongle)
 *   B  UAC 2, asynchronous with explicit feedback, 24 bit, 48 kHz only
 * It checks the enumeration (direct and behind a hub), the choice of alternate setting and rate, the class requests,
 * and 20 s of streaming: packet sizes, the card's buffer, the ring's fill, underruns, and the signal (SNR of a sine).
 * It does not test the controller itself: the register sequences need the FM-1 (see docs/USB-HOST.md).
 *   cc -O2 -DUSBH_TEST -Itests -Iplatform/mvave tests/usbh_test.c -lm && ./a.out */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../platform/mvave/usbh.c"

#define CHECK(c, ...)                                                  \
  do {                                                                 \
    if (!(c)) {                                                        \
      printf("FAIL %s:%d: ", __FILE__, __LINE__);                      \
      printf(__VA_ARGS__);                                             \
      printf("\n");                                                    \
      exit(1);                                                         \
    }                                                                  \
  } while (0)

/* --------------------------------------------------------------------------------------- time --- */
static uint64_t now_us;
static void sim_advance_us(uint64_t us);
uint32_t fm1_millis(void) { return (uint32_t)(now_us / 1000u); }
void fm1_device_delay(unsigned ms) { sim_advance_us((uint64_t)ms * 1000u); }
static int pc_connected;
int fm1_device_usb_connected(void) { return pc_connected; }

/* ------------------------------------------------------------------------------------ devices --- */
enum { K_CARD, K_HUB };
typedef struct {
  int present, kind, addr, cfg, alt, iface_alt[4];
  const uint8_t *cfgd;
  int cfglen;
  uint8_t ddesc[18];
  const char *product;
  int uac2, rates_ok[2]; /* 44100, 48000 */
  uint32_t rate, ep_rate;
  uint32_t says; /* a UAC 2 clock that answers GET_CUR with this, whatever it runs at */
  /* hub */
  int ports, port_pow[8], port_en[8], c_conn[8], c_reset[8], port_dev[8];
  uint32_t set_cur, get_cur;
  uint32_t wake_ms;   /* answers only this long after its port reset */
  uint64_t awake_us;
} dev_t_;
#define NDEV 7
static dev_t_ dv[NDEV];
static int root = -1, dflt = -1; /* device on the root port, device at address 0 */
static int addr0_clash, port_offs, tx_badaddr; /* two devices at address 0; ports disabled; packets to a wrong address */
static int card; /* the streaming card's index */

static const uint8_t CFG_A[] = {
    9, 2, 0, 0, 2, 1, 0, 0x80, 50,
    9, 4, 0, 0, 0, 1, 1, 0, 0,                         /* IF0 audio control, UAC 1 */
    9, 0x24, 1, 0, 1, 30, 0, 1, 1,
    12, 0x24, 2, 1, 1, 1, 0, 2, 3, 0, 0, 0,            /* input terminal (USB streaming) */
    9, 0x24, 3, 3, 1, 3, 0, 1, 0,                      /* output terminal (speaker) */
    9, 4, 1, 0, 0, 1, 2, 0, 0,                         /* IF1 AS alt 0 */
    9, 4, 1, 1, 1, 1, 2, 0, 0,                         /* IF1 AS alt 1: 16 bit */
    7, 0x24, 1, 1, 1, 1, 0,
    14, 0x24, 2, 1, 2, 2, 16, 2, 0x44, 0xAC, 0, 0x80, 0xBB, 0,
    9, 5, 0x01, 0x09, 192, 0, 1, 0, 0,
    7, 0x25, 1, 1, 0, 0, 0,
    9, 4, 1, 2, 1, 1, 2, 0, 0,                         /* IF1 AS alt 2: 24 bit */
    7, 0x24, 1, 1, 1, 1, 0,
    14, 0x24, 2, 1, 2, 3, 24, 2, 0x44, 0xAC, 0, 0x80, 0xBB, 0,
    9, 5, 0x01, 0x09, 0x20, 1, 1, 0, 0,                /* 288 */
    7, 0x25, 1, 1, 0, 0, 0,
};
static const uint8_t CFG_B[] = {
    9, 2, 0, 0, 2, 1, 0, 0x80, 50,
    8, 0x0B, 0, 2, 1, 0, 0x20, 0,                      /* IAD */
    9, 4, 0, 0, 0, 1, 1, 0x20, 0,                      /* IF0 audio control, UAC 2 */
    9, 0x24, 1, 0, 2, 8, 64, 0, 0,
    8, 0x24, 0x0B, 0x28, 1, 0x10, 3, 0,                /* clock selector 0x28 <- source 0x10 */
    8, 0x24, 0x0A, 0x10, 1, 7, 0, 0,                   /* clock source 0x10 */
    17, 0x24, 2, 2, 1, 1, 0, 0x28, 2, 3, 0, 0, 0, 0, 0, 0, 0,  /* input terminal 2, clock 0x28 */
    9, 4, 1, 0, 0, 1, 2, 0x20, 0,                      /* IF1 AS alt 0 */
    9, 4, 1, 1, 2, 1, 2, 0x20, 0,                      /* IF1 AS alt 1 */
    16, 0x24, 1, 2, 0, 1, 1, 0, 0, 0, 2, 3, 0, 0, 0, 0,
    6, 0x24, 2, 1, 3, 24,
    7, 5, 0x02, 0x05, 0x2C, 1, 1,                      /* OUT iso async, 300 */
    8, 0x25, 1, 0, 0, 0, 0, 0,
    7, 5, 0x82, 0x11, 3, 0, 1,                         /* IN iso feedback */
};
/* card C: UAC 2, 48 kHz, async with feedback, a stereo and a four-channel setting (four outputs) */
static const uint8_t CFG_C[] = {
    9, 2, 0, 0, 2, 1, 0, 0x80, 50,
    8, 0x0B, 0, 2, 1, 0, 0x20, 0,
    9, 4, 0, 0, 0, 1, 1, 0x20, 0,
    9, 0x24, 1, 0, 2, 8, 64, 0, 0,
    8, 0x24, 0x0A, 0x10, 1, 7, 0, 0,                   /* clock source 0x10 */
    17, 0x24, 2, 2, 1, 1, 0, 0x10, 4, 0x0F, 0, 0, 0, 0, 0, 0, 0,
    9, 4, 1, 0, 0, 1, 2, 0x20, 0,
    9, 4, 1, 1, 2, 1, 2, 0x20, 0,                      /* alt 1: stereo */
    16, 0x24, 1, 2, 0, 1, 1, 0, 0, 0, 2, 3, 0, 0, 0, 0,
    6, 0x24, 2, 1, 3, 24,
    7, 5, 0x02, 0x05, 0x2C, 1, 1,
    8, 0x25, 1, 0, 0, 0, 0, 0,
    7, 5, 0x82, 0x11, 3, 0, 1,
    9, 4, 1, 2, 2, 1, 2, 0x20, 0,                      /* alt 2: four channels */
    16, 0x24, 1, 2, 0, 1, 1, 0, 0, 0, 4, 0x0F, 0, 0, 0, 0,
    6, 0x24, 2, 1, 3, 24,
    7, 5, 0x02, 0x05, 0x58, 2, 1,                      /* 600 */
    8, 0x25, 1, 0, 0, 0, 0, 0,
    7, 5, 0x82, 0x11, 3, 0, 1,
};
static const uint8_t CFG_HUB[] = {9, 2, 25, 0, 1, 1, 0, 0xE0, 50, 9, 4, 0, 0, 1, 9, 0, 0, 0, 7, 5, 0x81, 3, 1, 0, 12};
static uint8_t cfga[sizeof CFG_A], cfgb[sizeof CFG_B], cfgc[sizeof CFG_C];

static void dev_init(int i, int kind, const uint8_t *cfg, int len, const char *prod) {
  memset(&dv[i], 0, sizeof dv[i]);
  dv[i].present = 1, dv[i].kind = kind, dv[i].cfgd = cfg, dv[i].cfglen = len, dv[i].product = prod;
  uint8_t d[18] = {18, 1, 0, 2, kind == K_HUB ? 9 : 0, 0, 0, 64, 0x34, 0x12, 0x78, 0x56, 0, 1, 0, prod ? 2 : 0, 0, 1};
  memcpy(dv[i].ddesc, d, 18);
}

/* ------------------------------------------------------------------------------------ the SIE --- */
static uint32_t con0, con1, io_con0, misc[16];
static uint8_t faddr, index_reg, devctl, csr0, count0, power;
static uint8_t rsp[600];
static int rsp_len, rsp_pos, rsp_mps, out_pending, setup_dev, stall_next;
static uint8_t setup[8];
static uint32_t frame;
/* the stream as the card sees it */
static int tx_pending, tx_len, tx_type, tx_csr2, fb_req, fb_ready, fb_count;
static uint32_t packets, pkt_min = 9999, pkt_max, bytes_bad;
static double card_buf, card_rate_true; /* async card: frames waiting in its buffer, its real rate */
static double card_buf_min = 1e9, card_buf_max = -1e9;
static int16_t *capL;
static int32_t *capL24;
static uint32_t cap_n, cap_max;
static int cap_ch;          /* the channel captured */
static uint32_t nz[8];      /* non-zero samples per channel */

volatile uint32_t *hw_reg(uint32_t a) {
  static uint32_t dummy;
  switch (a) {
  case 0x11800u:
    con0 = (con0 & ~(3u << 16)) | ((root >= 0 && dv[root].present) ? 1u << 17 : 0u); /* D+ up: full speed */
    return &con0;
  case 0x11804u: return &con1;
  case 0x51000u: return &io_con0;
  default:
    if (a >= 0x11808u && a < 0x11848u) {
      return &misc[(a - 0x11808u) / 4u];
    }
    return &dummy;
  }
}
#define EP4_CNT misc[(0x11834u - 0x11808u) / 4u]
#define EP0_CNTR misc[0]

/* the device is plugged in, and so is every hub above it, their ports powered and enabled */
static int reach(int i) {
  if (i == root) {
    return dv[i].present;
  }
  for (int j = 0; j < NDEV; j++) {
    for (int p = 1; p < 8; p++) {
      if (i > 0 && j != i && dv[j].kind == K_HUB && dv[j].port_dev[p] == i) {
        return dv[i].present && dv[j].port_pow[p] && dv[j].port_en[p] && reach(j);
      }
    }
  }
  return 0;
}
static dev_t_ *by_addr(int a) {
  if (a == 0) {
    return dflt >= 0 && reach(dflt) && now_us >= dv[dflt].awake_us ? &dv[dflt] : 0;
  }
  for (int i = 0; i < NDEV; i++) {
    if (reach(i) && dv[i].addr == a && i != dflt) {
      return &dv[i];
    }
  }
  return 0;
}
static void reply(const uint8_t *d, int n, int want) {
  n = n > want ? want : n;
  memcpy(rsp, d, (size_t)n);
  rsp_len = n, rsp_pos = 0;
}
static int hub_index(dev_t_ *d) { return (int)(d - dv); }

static void bus_reset_root(void) {
  for (int i = 0; i < NDEV; i++) {
    dv[i].addr = 0, dv[i].cfg = 0;
    memset(dv[i].port_pow, 0, sizeof dv[i].port_pow);
    memset(dv[i].port_en, 0, sizeof dv[i].port_en);
  }
  dflt = root;
}

static void do_setup(void) {
  dev_t_ *d = by_addr(faddr);
  uint8_t rt = setup[0], rq = setup[1];
  uint16_t val = (uint16_t)(setup[2] | setup[3] << 8), idx = (uint16_t)(setup[4] | setup[5] << 8),
           len = (uint16_t)(setup[6] | setup[7] << 8);
  rsp_len = 0, out_pending = 0, stall_next = 0;
  if (!d) {
    csr0 = 0x10; /* no answer */
    return;
  }
  setup_dev = (int)(d - dv);
  rsp_mps = d->ddesc[7];
  if (rt == 0x80 && rq == 6) {
    int type = val >> 8;
    if (type == 1) {
      reply(d->ddesc, 18, len);
    } else if (type == 2) {
      reply(d->cfgd, d->cfglen, len);
    } else if (type == 3 && (val & 0xFF) == 0) {
      uint8_t s0[4] = {4, 3, 9, 4};
      reply(s0, 4, len);
    } else if (type == 3 && d->product) {
      uint8_t s[64];
      int n = (int)strlen(d->product);
      s[0] = (uint8_t)(2 + 2 * n), s[1] = 3;
      for (int k = 0; k < n; k++) {
        s[2 + 2 * k] = (uint8_t)d->product[k], s[3 + 2 * k] = 0;
      }
      reply(s, 2 + 2 * n, len);
    } else {
      stall_next = 1;
    }
  } else if (rt == 0 && rq == 5) {
    /* SET_ADDRESS: after the status stage */
  } else if (rt == 0 && rq == 9) {
    d->cfg = val;
  } else if (rt == 1 && rq == 11) {
    d->iface_alt[idx & 3] = val;
    d->alt = val;
  } else if (d->kind == K_HUB && rt == 0xA0 && rq == 6) {
    uint8_t h[9] = {9, 0x29, (uint8_t)d->ports, 0, 0, 50, 0, 0, 0xFF};
    reply(h, 9, len);
  } else if (d->kind == K_HUB && rt == 0x23 && (rq == 3 || rq == 1)) {
    int p = idx;
    if (rq == 3 && val == 8) {
      d->port_pow[p] = 1;
      if (d->port_dev[p]) {
        d->c_conn[p] = 1;
      }
    } else if (rq == 3 && val == 4) { /* reset: the device on the port goes to address 0 */
      if (d->port_dev[p] && dv[d->port_dev[p]].present) {
        dev_t_ *c = &dv[d->port_dev[p]];
        if (dflt >= 0 && dflt != d->port_dev[p] && dflt != root) { /* (a disabled port takes its device from dflt) */
          addr0_clash++;
        }
        c->addr = 0, c->cfg = 0;
        c->awake_us = now_us + (uint64_t)c->wake_ms * 1000u;
        dflt = d->port_dev[p];
        d->port_en[p] = 1;
      }
      d->c_reset[p] = 1;
    } else if (rq == 1 && val == 1) { /* PORT_ENABLE off: the device behind it hears nothing more */
      d->port_en[p] = 0;
      port_offs++;
      if (dflt == d->port_dev[p]) {
        dflt = -1;
      }
    } else if (rq == 1 && val == 20) {
      d->c_reset[p] = 0;
    } else if (rq == 1 && val == 16) {
      d->c_conn[p] = 0;
    }
  } else if (d->kind == K_HUB && rt == 0xA3 && rq == 0) {
    int p = idx, on = d->port_pow[p] && d->port_dev[p] && dv[d->port_dev[p]].present;
    uint16_t st = (uint16_t)((on ? 1 : 0) | (d->port_en[p] ? 2 : 0) | (d->port_pow[p] ? 0x100 : 0));
    uint16_t ch = (uint16_t)((d->c_conn[p] ? 1 : 0) | (d->c_reset[p] ? 0x10 : 0));
    uint8_t b[4] = {(uint8_t)st, (uint8_t)(st >> 8), (uint8_t)ch, (uint8_t)(ch >> 8)};
    reply(b, 4, len);
  } else if (d->kind == K_CARD && !d->uac2 && rt == 0x22 && rq == 1) {
    out_pending = len; /* UAC 1 SET_CUR sampling frequency at the endpoint: the data stage follows */
  } else if (d->kind == K_CARD && d->uac2 && rt == 0x21 && rq == 1 && (val >> 8) == 1) {
    out_pending = len;
  } else if (d->kind == K_CARD && d->uac2 && rt == 0xA1 && rq == 1 && (val >> 8) == 1) {
    uint32_t gr = d->says ? d->says : d->rate;
    uint8_t b[4] = {(uint8_t)gr, (uint8_t)(gr >> 8), (uint8_t)(gr >> 16), 0};
    d->get_cur++;
    reply(b, 4, len);
  } else {
    stall_next = 1;
  }
  csr0 = 0; /* SETUP sent */
}
static void do_out_data(void) {
  dev_t_ *d = &dv[setup_dev];
  uint32_t r = (uint32_t)ep0buf[0] | (uint32_t)ep0buf[1] << 8 | (uint32_t)ep0buf[2] << 16;
  int k = r == 44100u ? 0 : r == 48000u ? 1 : -1;
  d->set_cur++;
  if (k < 0 || !d->rates_ok[k]) {
    if (d->uac2) {
      csr0 = 0; /* a UAC 2 clock takes it and stays where it was */
    } else {
      csr0 = 0x04;
    }
    return;
  }
  d->rate = r;
  csr0 = 0;
}

static void sie_wr(uint32_t r, uint32_t v) {
  if (!(con0 & 4u)) {
    return;
  }
  switch (r) {
  case S_FADDR: faddr = (uint8_t)v; return;
  case S_POWER:
    if ((v & 8u) && !(power & 8u)) {
      bus_reset_root();
    }
    power = (uint8_t)v;
    return;
  case S_INDEX: index_reg = (uint8_t)v; return;
  case S_DEVCTL: devctl = (uint8_t)v; return;
  default: break;
  }
  if (index_reg == 0 && r == S_CSR0) {
    if (v == 0x0Au) {
      memcpy(setup, ep0buf, 8);
      do_setup();
    } else if (v == 0x20u) { /* ReqPkt (data IN) */
      if (stall_next) {
        csr0 = 0x04;
        return;
      }
      int n = rsp_len - rsp_pos;
      n = n > rsp_mps ? rsp_mps : n;
      memcpy(ep0buf, rsp + rsp_pos, (size_t)n);
      rsp_pos += n;
      count0 = (uint8_t)n;
      csr0 = 0x01;
    } else if (v == 0x02u) { /* OUT data */
      if (stall_next) {
        csr0 = 0x04;
        return;
      }
      do_out_data();
    } else if (v == 0x42u) {
      csr0 = 0;
    } else if (v == 0x60u) { /* status IN */
      if (stall_next) {
        csr0 = 0x04;
        return;
      }
      if (setup[0] == 0 && setup[1] == 5 && setup_dev >= 0) { /* SET_ADDRESS takes effect now */
        dv[setup_dev].addr = setup[2];
        if (dflt == setup_dev) {
          dflt = -1;
        }
      }
      csr0 = 0x01;
    } else {
      csr0 = (uint8_t)v;
    }
    return;
  }
  if (index_reg == EP_TX) {
    if (r == S_TXCSR1) {
      if (v & 0x08u) {
        tx_pending = 0;
      }
      if (v & 0x01u) {
        tx_badaddr += faddr != dv[card].addr;
        tx_pending = 1;
        tx_len = (int)EP4_CNT;
      }
    } else if (r == S_TXTYPE) {
      tx_type = (int)v;
    } else if (r == S_TXCSR2) {
      tx_csr2 = (int)v;
    }
    return;
  }
  if (index_reg == EP_FB && r == S_RXCSR1) {
    if (v & 0x10u) {
      fb_ready = 0;
    }
    if (v & 0x20u) {
      fb_req = 1;
    }
  }
}
static uint32_t sie_rd(uint32_t r) {
  if (!(con0 & 4u)) {
    return 0;
  }
  if (r == S_FRAME1) {
    return frame & 0xFFu;
  }
  if (r == S_DEVCTL) {
    return devctl | 0x40u;
  }
  if (index_reg == 0 && r == S_CSR0) {
    return csr0;
  }
  if (index_reg == 0 && r == S_COUNT0) {
    return count0;
  }
  if (index_reg == EP_TX && r == S_TXCSR1) {
    return tx_pending ? 1u : 0u;
  }
  if (index_reg == EP_FB && r == S_RXCSR1) {
    return (fb_ready ? 1u : 0u) | (fb_req ? 0x20u : 0u);
  }
  if (index_reg == EP_FB && r == S_RXCOUNT1) {
    return (uint32_t)fb_count;
  }
  return 0;
}

/* ------------------------------------------------------------------------------- the simulation --- */
static double fm_rate = 44118.0, sine_hz = 997.0, fm_phase_t; /* the FM-1's true rate; time of its next block */
static uint64_t fm_samples;
static double card_acc; /* async: frames the card consumed, fraction */

static void card_frame(void) {
  dev_t_ *c = &dv[card];
  int fsz = uh.fsz;
  if (tx_pending) {
    int n = tx_len / fsz;
    uint8_t *b = txbuf[uh.tog ^ 1u]; /* (the ISR toggled after the send) */
    if (tx_len % fsz) {
      bytes_bad++;
    }
    packets++;
    pkt_min = (uint32_t)n < pkt_min ? (uint32_t)n : pkt_min;
    pkt_max = (uint32_t)n > pkt_max ? (uint32_t)n : pkt_max;
    for (int f = 0; f < n; f++) {
      for (int c = 0; c < (int)uh.ch && c < 8; c++) {
        const uint8_t *q = b + f * fsz + c * uh.sub;
        int any = 0;
        for (int k = 0; k < (int)uh.sub; k++) {
          any |= q[k];
        }
        nz[c] += any != 0;
      }
    }
    for (int f = 0; f < n && cap_n < cap_max; f++) {
      const uint8_t *p = b + f * fsz + cap_ch * uh.sub;
      int32_t v = uh.sub == 2 ? (int32_t)(int16_t)(p[0] | p[1] << 8) << 8
                              : uh.sub == 3 ? ((int32_t)((uint32_t)p[0] << 8 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 24) >> 8)
                                            : ((int32_t)((uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24) >> 8);
      capL24[cap_n++] = v;
    }
    card_buf += n;
    tx_pending = 0;
  }
  (void)c;
  if (uh.sync == 1u) { /* async: the card plays at its own rate */
    card_acc += card_rate_true / 1000.0;
    int k = (int)card_acc;
    card_acc -= k;
    card_buf -= k;
    if (packets > 2000) {
      card_buf_min = card_buf < card_buf_min ? card_buf : card_buf_min;
      card_buf_max = card_buf > card_buf_max ? card_buf : card_buf_max;
    }
  }
  if (fb_req && uh.fb_ep) { /* the feedback: frames a ms, 10.14 */
    uint32_t q = (uint32_t)(card_rate_true / 1000.0 * 16384.0 + 0.5);
    fbbuf[0] = (uint8_t)q, fbbuf[1] = (uint8_t)(q >> 8), fbbuf[2] = (uint8_t)(q >> 16);
    fb_count = 3, fb_ready = 1, fb_req = 0;
  }
}
static void fm_block(void) {
  int32_t q[2 * MV_BLOCK];
  for (int i = 0; i < MV_BLOCK; i++) {
    double t = (double)(fm_samples + i) / fm_rate;
    int32_t v = (int32_t)lrint(sin(2 * M_PI * sine_hz * t) * 0.5 * 8388607.0);
    q[2 * i] = v, q[2 * i + 1] = -v;
  }
  fm_samples += MV_BLOCK;
  mv_usbh_push(q);
}
static void sim_advance_us(uint64_t us) {
  uint64_t end = now_us + us;
  while (now_us < end) {
    now_us += 100;
    if (now_us % 1000u == 0) {
      frame++;
      card_frame();
    }
    if ((double)now_us / 1e6 >= fm_phase_t) {
      fm_phase_t += MV_BLOCK / fm_rate;
      fm_block();
    }
    mv_usbh_isr();
  }
}

/* the SNR of the captured left channel against a fitted sine (0.1 s pieces after the first 6 s): the best of a
 * coarse and then a fine search on the frequency (the PI loop moves the rate by a few ppm) */
static double fit(uint32_t s0, uint32_t seg, double ww) {
  double sc = 0, ss = 0, cc = 0, xs = 0, xc = 0, xx = 0;
  for (uint32_t i = 0; i < seg; i++) {
    double x = capL24[s0 + i], c = cos(ww * i), s = sin(ww * i);
    sc += s * c, ss += s * s, cc += c * c, xs += x * s, xc += x * c, xx += x * x;
  }
  double det = ss * cc - sc * sc, a = (xs * cc - xc * sc) / det, b = (xc * ss - xs * sc) / det;
  double sig = a * xs + b * xc, res = xx - sig;
  return 10 * log10(sig / (res > 1e-9 ? res : 1e-9));
}
static double snr_db(double fs) {
  double worst = 1e9;
  uint32_t seg = (uint32_t)(fs * 0.1), start = (uint32_t)(fs * 6);
  for (uint32_t s0 = start; s0 + seg <= cap_n; s0 += seg * 5) {
    double w = 2 * M_PI * sine_hz / fs, best = -1e9, bk = 0;
    for (int k = -60; k <= 60; k++) {
      double v = fit(s0, seg, w * (1 + k * 5e-6));
      if (v > best) best = v, bk = k * 5e-6;
    }
    for (int k = -50; k <= 50; k++) {
      double v = fit(s0, seg, w * (1 + bk + k * 1e-7));
      best = v > best ? v : best;
    }
    worst = best < worst ? best : worst;
  }
  return worst;
}

static void reset_world(void) {
  memset(&uh, 0, sizeof uh);
  rb_w = rb_r = 0;
  now_us = 0, frame = 0, con0 = con1 = 0, csr0 = 0, power = 0, devctl = 0;
  tx_pending = fb_req = fb_ready = 0, packets = 0, pkt_min = 9999, pkt_max = 0, bytes_bad = 0;
  card_buf = 0, card_acc = 0, card_buf_min = 1e9, card_buf_max = -1e9, cap_n = 0;
  fm_phase_t = 0, fm_samples = 0;
  root = dflt = -1;
  port_offs = 0;
  cap_ch = 0;
  memset(nz, 0, sizeof nz);
  memset(dv, 0, sizeof dv);
}
static void run_task_ms(uint32_t ms) {
  uint64_t end = now_us + (uint64_t)ms * 1000u;
  while (now_us < end) {
    mv_usbh_task();
    sim_advance_us(1000);
  }
}

static void stream_check(const char *what, double fs_nominal, double card_true, uint32_t nmin, uint32_t nmax, int bits) {
  card_rate_true = card_true;
  run_task_ms(20000);
  struct mv_usbh_info inf;
  mv_usbh_info(&inf);
  double snr = snr_db(card_true);
  if (getenv("USBH_DUMP")) {
    FILE *f = fopen(getenv("USBH_DUMP"), "wb");
    fwrite(capL24, sizeof *capL24, cap_n, f);
    fclose(f);
  }
  printf("  %s: %u pkts %u..%u frames, under %u over %u, fill %u/%u, ppm %d, fb %u, card buf %.0f..%.0f, SNR %.1f dB\n",
         what, packets, pkt_min, pkt_max, inf.under, inf.over, inf.fill, inf.target, inf.ppm, inf.fbn,
         card_buf_min, card_buf_max, snr);
  CHECK(inf.state == MV_UH_RUN, "not running");
  CHECK(inf.rate == (uint32_t)fs_nominal, "rate %u", inf.rate);
  CHECK(inf.bits == bits, "bits %u", inf.bits);
  CHECK(bytes_bad == 0, "partial frames");
  CHECK(packets > 19000, "packets %u", packets);
  CHECK(pkt_min >= nmin && pkt_max <= nmax, "packet sizes %u..%u", pkt_min, pkt_max);
  CHECK(inf.under <= 1, "underruns %u", inf.under); /* (one at most: the start) */
  CHECK(inf.over == 0, "overruns");
  CHECK(inf.fill > inf.target - 40 && inf.fill < inf.target + 40, "fill %u", inf.fill);
  CHECK(snr > (bits == 16 ? 70.0 : 78.0), "SNR %.1f", snr); /* (an SBC source itself: ~60..70 dB) */
  if (uh.sync == 1u) {
    CHECK(card_buf_max - card_buf_min < 6, "async card buffer drifts %.0f..%.0f", card_buf_min, card_buf_max);
  }
}

/* device i pulled from port p of hub h, and put back (as new: no address, and if a hub its ports off) */
static void unplug(int h, int p, int i) {
  dv[i].present = 0;
  dv[h].port_en[p] = 0, dv[h].c_conn[p] = 1;
  if (dflt == i) {
    dflt = -1;
  }
}
static void fresh(int i) {
  dv[i].addr = 0, dv[i].cfg = 0, dv[i].alt = 0;
  memset(dv[i].port_pow, 0, sizeof dv[i].port_pow);
  memset(dv[i].port_en, 0, sizeof dv[i].port_en);
  memset(dv[i].c_conn, 0, sizeof dv[i].c_conn);
  for (int p = 1; p < 8; p++) {
    if (dv[i].kind == K_HUB && dv[i].port_dev[p]) {
      fresh(dv[i].port_dev[p]);
    }
  }
}
static void replug(int h, int p, int i) {
  fresh(i);
  dv[i].present = 1;
  dv[h].c_conn[p] = 1;
}
/* the playing card (or a hub above it) is unplugged from port p of hub h: the stream stops within the second, the
 * hub is waited on; plugged in again it plays again */
static void unplug_check(const char *what, int h, int p, int i, int hubs_left) {
  struct mv_usbh_info inf;
  uint32_t ms = 0, pk;
  mv_usbh_info(&inf);
  CHECK(inf.state == MV_UH_RUN && mv_usbh_playing(), "%s: not playing before the unplug (state %u)", what, inf.state);
  unplug(h, p, i);
  while (mv_usbh_playing() && ms < 1000u) {
    run_task_ms(1);
    ms++;
  }
  run_task_ms(2); /* (the task takes note) */
  mv_usbh_info(&inf);
  CHECK(!mv_usbh_playing() && inf.state == MV_UH_HUB, "%s: unplug not noticed, state %u", what, inf.state);
  CHECK(ms <= 300u, "%s: unplug noticed after %u ms", what, ms);
  run_task_ms(1500);
  mv_usbh_info(&inf);
  CHECK(inf.state == MV_UH_HUB && inf.hubs == hubs_left, "%s: unplugged: state %u hubs %u", what, inf.state, inf.hubs);
  replug(h, p, i);
  run_task_ms(4000);
  mv_usbh_info(&inf);
  CHECK(inf.state == MV_UH_RUN && mv_usbh_playing() && inf.diag == 0, "%s: replug: state %u diag %u", what, inf.state, inf.diag);
  CHECK(uh.dev == dv[card].addr && dv[card].cfg == 1 && dv[card].alt, "%s: replug: card addr %d alt %d", what, dv[card].addr, dv[card].alt);
  pk = packets;
  run_task_ms(1000);
  CHECK(packets - pk >= 995u, "%s: replug: %u packets in a second", what, packets - pk);
  printf("  %s: noticed after %u ms, plays again\n", what, ms);
}

int main(void) {
  cap_max = 48000u * 25u;
  capL24 = malloc(cap_max * sizeof *capL24);
  capL = 0;
  memcpy(cfga, CFG_A, sizeof CFG_A);
  cfga[2] = (uint8_t)sizeof CFG_A;
  memcpy(cfgb, CFG_B, sizeof CFG_B);
  cfgb[2] = (uint8_t)sizeof CFG_B;
  memcpy(cfgc, CFG_C, sizeof CFG_C);
  cfgc[2] = (uint8_t)sizeof CFG_C;

  /* 1. a computer on the port: refused */
  reset_world();
  pc_connected = 1;
  mv_usbh_enable(1);
  run_task_ms(50);
  struct mv_usbh_info inf;
  mv_usbh_info(&inf);
  CHECK(inf.state == MV_UH_PC && !mv_usbh_active(), "host mode taken with a computer on the port");
  pc_connected = 0;
  printf("ok  computer on the port: refused\n");

  /* 2. card A directly, FM-1 at 44118 Hz: 44.1 kHz 24 bit, adaptive */
  reset_world();
  dev_init(0, K_CARD, cfga, sizeof CFG_A, "USB Audio Device");
  dv[0].rates_ok[0] = dv[0].rates_ok[1] = 1;
  root = 0;
  card = 0;
  mv_usbh_enable(1);
  run_task_ms(1500);
  mv_usbh_info(&inf);
  CHECK(inf.state == MV_UH_RUN, "card A direct: state %u", inf.state);
  CHECK(dv[0].alt == 2 && dv[0].rate == 44100 && dv[0].cfg == 1, "card A: alt %d rate %u", dv[0].alt, dv[0].rate);
  CHECK(!strcmp(inf.name, "USB Audio Device"), "name '%s'", inf.name);
  CHECK((tx_type & 0x30) == 0x10 && (tx_type & 15) == 1, "TXTYPE %x", tx_type);
  stream_check("A direct 44.1k/24", 44100, 44100, 44, 45, 24);
  printf("ok  card A (UAC1 adaptive) direct\n");

  /* 3. card A behind a hub (port 3), FM-1 300 ppm slow */
  reset_world();
  dev_init(0, K_HUB, CFG_HUB, sizeof CFG_HUB, 0);
  dv[0].ports = 4;
  dev_init(1, K_CARD, cfga, sizeof CFG_A, "USB Audio Device");
  dv[1].rates_ok[0] = dv[1].rates_ok[1] = 1;
  dv[0].port_dev[3] = 1;
  root = 0, card = 1;
  fm_rate = 44118.0 * (1 - 300e-6);
  mv_usbh_enable(1);
  run_task_ms(3000);
  mv_usbh_info(&inf);
  CHECK(inf.state == MV_UH_RUN, "card A behind a hub: state %u", inf.state);
  CHECK(dv[1].addr == 2 && dv[1].alt == 2, "card behind hub: addr %d alt %d", dv[1].addr, dv[1].alt);
  CHECK(inf.hubs == 1, "hubs %u", inf.hubs);
  stream_check("A hub 44.1k/24", 44100, 44100, 44, 45, 24);
  printf("ok  card A behind a hub\n");

  /* 4. card B (UAC 2, 48 kHz only, async with feedback, its clock +80 ppm) directly, FM-1 +200 ppm */
  reset_world();
  dev_init(0, K_CARD, cfgb, sizeof CFG_B, "Async Interface");
  dv[0].uac2 = 1, dv[0].rates_ok[1] = 1, dv[0].rate = 48000, card_rate_true = 48000;
  root = 0, card = 0;
  fm_rate = 44118.0 * (1 + 200e-6);
  mv_usbh_enable(1);
  run_task_ms(1500);
  mv_usbh_info(&inf);
  CHECK(inf.state == MV_UH_RUN, "card B: state %u", inf.state);
  CHECK(dv[0].rate == 48000 && dv[0].alt == 1 && inf.uac == 2 && inf.feedback, "card B: rate %u alt %d", dv[0].rate, dv[0].alt);
  CHECK(dv[0].get_cur >= 2, "card B: the rate was not read back");
  stream_check("B async 48k/24", 48000, 48000 * (1 + 80e-6), 48, 49, 24);
  printf("ok  card B (UAC2 async + feedback)\n");

  /* 5. a hub with nothing on it, then the card is plugged into port 1 */
  reset_world();
  dev_init(0, K_HUB, CFG_HUB, sizeof CFG_HUB, 0);
  dv[0].ports = 4;
  dev_init(1, K_CARD, cfga, sizeof CFG_A, "Late Card");
  dv[1].rates_ok[0] = 1;
  dv[1].present = 0;
  dv[0].port_dev[1] = 1;
  root = 0, card = 1;
  fm_rate = 44118.0;
  mv_usbh_enable(1);
  run_task_ms(2000);
  mv_usbh_info(&inf);
  CHECK(inf.state == MV_UH_HUB, "empty hub: state %u", inf.state);
  dv[1].present = 1;
  dv[0].c_conn[1] = 1;
  run_task_ms(2000);
  mv_usbh_info(&inf);
  CHECK(inf.state == MV_UH_RUN && !strcmp(inf.name, "Late Card"), "hot-plug behind the hub: state %u", inf.state);
  printf("ok  card plugged into a waiting hub\n");

  /* 6. unplugged while streaming: back to waiting, then again */
  dv[0].present = 0; /* the whole hub */
  run_task_ms(200);
  mv_usbh_info(&inf);
  CHECK(inf.state == MV_UH_WAIT, "unplug: state %u", inf.state);
  dv[0].present = 1;
  dv[0].c_conn[1] = 1;
  run_task_ms(3000);
  mv_usbh_info(&inf);
  CHECK(inf.state == MV_UH_RUN, "replug: state %u", inf.state);
  printf("ok  unplug and replug\n");

  /* 7. a device without audio out */
  reset_world();
  static const uint8_t KBD[] = {9, 2, 18, 0, 1, 1, 0, 0x80, 50, 9, 4, 0, 0, 1, 3, 1, 1, 0};
  dev_init(0, K_CARD, KBD, sizeof KBD, "Keyboard");
  root = 0;
  mv_usbh_enable(1);
  run_task_ms(1500);
  mv_usbh_info(&inf);
  CHECK(inf.state == MV_UH_NOAUDIO, "keyboard: state %u", inf.state);
  CHECK(!strcmp(inf.name, "Keyboard"), "no-audio device's name '%s'", inf.name);
  CHECK(inf.diag == MV_UD_NOAUDIO && inf.vid == 0x1234 && inf.pid == 0x5678, "diag %u %04x:%04x", inf.diag, inf.vid, inf.pid);
  printf("ok  device without audio: KEIN AUDIO (named)\n");

  /* 8. two hubs in a row (a powered hub, the interface's own hub), a four-channel card behind them, the sound
   *    on outputs 3/4; then switched to 1/2 while it plays */
  reset_world();
  dev_init(0, K_HUB, CFG_HUB, sizeof CFG_HUB, 0);
  dv[0].ports = 4;
  dev_init(1, K_HUB, CFG_HUB, sizeof CFG_HUB, 0);
  dv[1].ports = 2;
  dev_init(2, K_CARD, cfgc, sizeof CFG_C, "Quad Interface");
  dv[2].uac2 = 1, dv[2].rates_ok[1] = 1, dv[2].rate = 48000, card_rate_true = 48000;
  dv[0].port_dev[2] = 1, dv[1].port_dev[1] = 2;
  root = 0, card = 2;
  fm_rate = 44118.0;
  mv_usbh_output(1);
  cap_ch = 2;
  mv_usbh_enable(1);
  run_task_ms(4000);
  mv_usbh_info(&inf);
  CHECK(inf.state == MV_UH_RUN, "two hubs: state %u", inf.state);
  CHECK(inf.hubs == 2 && inf.ch == 4 && dv[2].alt == 2, "two hubs: hubs %u ch %u alt %d", inf.hubs, inf.ch, dv[2].alt);
  CHECK(!strcmp(inf.name, "Quad Interface"), "name '%s'", inf.name);
  stream_check("C 2 hubs 48k/24 out 3/4", 48000, 48000 * (1 - 40e-6), 47, 49, 24);
  CHECK(nz[2] > 100000 && nz[3] > 100000 && nz[0] == 0 && nz[1] == 0, "3/4: channels %u %u %u %u", nz[0], nz[1], nz[2], nz[3]);
  memset(nz, 0, sizeof nz);
  mv_usbh_output(0);
  run_task_ms(200);
  memset(nz, 0, sizeof nz);
  run_task_ms(1000);
  CHECK(nz[0] > 40000 && nz[1] > 40000 && nz[2] == 0 && nz[3] == 0, "1/2: channels %u %u %u %u", nz[0], nz[1], nz[2], nz[3]);
  mv_usbh_output(-1);
  run_task_ms(200);
  memset(nz, 0, sizeof nz);
  run_task_ms(1000);
  CHECK(nz[0] > 40000 && nz[2] > 40000, "every pair: channels %u %u %u %u", nz[0], nz[1], nz[2], nz[3]);
  mv_usbh_output(5); /* a pair the card does not have: 1/2 */
  run_task_ms(200);
  memset(nz, 0, sizeof nz);
  run_task_ms(1000);
  CHECK(nz[0] > 40000 && nz[2] == 0, "missing pair: channels %u %u %u %u", nz[0], nz[1], nz[2], nz[3]);
  mv_usbh_output(0);
  printf("ok  two hubs in a row, four channels, outputs 3/4 -> 1/2 -> all\n");

  /* 9. a hub waiting, then an interface with its own hub plugged into it */
  reset_world();
  dev_init(0, K_HUB, CFG_HUB, sizeof CFG_HUB, 0);
  dv[0].ports = 4;
  dev_init(1, K_HUB, CFG_HUB, sizeof CFG_HUB, 0);
  dv[1].ports = 2;
  dev_init(2, K_CARD, cfgc, sizeof CFG_C, "Late Quad");
  dv[2].uac2 = 1, dv[2].rates_ok[1] = 1, dv[2].rate = 48000, card_rate_true = 48000;
  dv[0].port_dev[4] = 1, dv[1].port_dev[2] = 2;
  dv[1].present = 0;
  root = 0, card = 2;
  mv_usbh_enable(1);
  run_task_ms(2000);
  mv_usbh_info(&inf);
  CHECK(inf.state == MV_UH_HUB && inf.hubs == 1, "waiting hub: state %u hubs %u", inf.state, inf.hubs);
  dv[1].present = 1;
  dv[0].c_conn[4] = 1;
  run_task_ms(3000);
  mv_usbh_info(&inf);
  CHECK(inf.state == MV_UH_RUN && inf.hubs == 2 && !strcmp(inf.name, "Late Quad"), "hub plugged into a hub: state %u hubs %u", inf.state, inf.hubs);
  printf("ok  an interface with its own hub plugged into a waiting hub\n");

  /* 10. a big hub (two hub chips in a row) and an interface with its own hub: three levels, the card plays */
  reset_world();
  for (int k = 0; k < 3; k++) {
    dev_init(k, K_HUB, CFG_HUB, sizeof CFG_HUB, 0);
    dv[k].ports = 4;
  }
  dev_init(3, K_CARD, cfgc, sizeof CFG_C, "Quad behind 3 hubs");
  dv[3].uac2 = 1, dv[3].rates_ok[1] = 1, dv[3].rate = 48000, card_rate_true = 48000;
  dv[0].port_dev[4] = 1, dv[1].port_dev[3] = 2, dv[2].port_dev[1] = 3;
  root = 0, card = 3;
  mv_usbh_enable(1);
  run_task_ms(4000);
  mv_usbh_info(&inf);
  CHECK(inf.state == MV_UH_RUN && inf.hubs == 3, "three hubs: state %u hubs %u", inf.state, inf.hubs);
  printf("ok  three hubs in a row (two-chip hub + the interface's hub)\n");

  /* 11. five hubs in a row: out of reach (four levels), the page says hub */
  reset_world();
  for (int k = 0; k < 5; k++) {
    dev_init(k, K_HUB, CFG_HUB, sizeof CFG_HUB, 0);
    dv[k].ports = 2;
    if (k) {
      dv[k - 1].port_dev[1] = k;
    }
  }
  dev_init(5, K_CARD, cfga, sizeof CFG_A, "Deep Card");
  dv[5].rates_ok[0] = 1;
  dv[4].port_dev[1] = 5;
  root = 0, card = 5;
  mv_usbh_enable(1);
  run_task_ms(5000);
  mv_usbh_info(&inf);
  CHECK(inf.state == MV_UH_HUB && inf.hubs == 4, "five hubs: state %u hubs %u", inf.state, inf.hubs);
  printf("ok  five hubs in a row: refused, the page shows the hubs\n");

  /* 12. a card that wakes slowly after its port reset (80 ms), behind two hubs: found on a later try */
  reset_world();
  dev_init(0, K_HUB, CFG_HUB, sizeof CFG_HUB, 0);
  dv[0].ports = 4;
  dev_init(1, K_HUB, CFG_HUB, sizeof CFG_HUB, 0);
  dv[1].ports = 2;
  dev_init(2, K_CARD, cfgc, sizeof CFG_C, "Sleepy Quad");
  dv[2].uac2 = 1, dv[2].rates_ok[1] = 1, dv[2].rate = 48000, card_rate_true = 48000, dv[2].wake_ms = 80;
  dv[0].port_dev[2] = 1, dv[1].port_dev[1] = 2;
  root = 0, card = 2;
  mv_usbh_enable(1);
  run_task_ms(4000);
  mv_usbh_info(&inf);
  CHECK(inf.state == MV_UH_RUN && !strcmp(inf.name, "Sleepy Quad"), "slow card: state %u diag %u", inf.state, inf.diag);
  printf("ok  a card slow to wake after its reset\n");

  /* 13. a card that never answers: the page names the step, the level and the port */
  reset_world();
  dev_init(0, K_HUB, CFG_HUB, sizeof CFG_HUB, 0);
  dv[0].ports = 4;
  dev_init(1, K_CARD, cfga, sizeof CFG_A, "Mute");
  dv[1].wake_ms = 100000;
  dv[0].port_dev[3] = 1;
  root = 0, card = 1;
  mv_usbh_enable(1);
  run_task_ms(15000);
  mv_usbh_info(&inf);
  CHECK(inf.state == MV_UH_HUB && inf.diag == MV_UD_NOANSWER && inf.diag_depth == 1 && inf.diag_port == 3,
        "silent card: state %u diag %u level %u port %u", inf.state, inf.diag, inf.diag_depth, inf.diag_port);
  CHECK(uh.retries == 5, "retries %u", uh.retries);
  CHECK(!dv[0].port_en[3] && port_offs >= 3, "silent card: its port left on (%d disabled)", port_offs);
  printf("ok  a silent card: diagnosed (no answer, level 1 port 3), tried again 5 times\n");

  /* 14. the card behind a hub is unplugged while it plays (the hub stays), then plugged in again; twice */
  reset_world();
  dev_init(0, K_HUB, CFG_HUB, sizeof CFG_HUB, 0);
  dv[0].ports = 4;
  dev_init(1, K_CARD, cfga, sizeof CFG_A, "USB Audio Device");
  dv[1].rates_ok[0] = dv[1].rates_ok[1] = 1;
  dv[0].port_dev[3] = 1;
  root = 0, card = 1;
  mv_usbh_enable(1);
  run_task_ms(5000);
  unplug_check("one hub", 0, 3, 1, 1);
  unplug_check("one hub, again", 0, 3, 1, 1);
  printf("ok  card unplugged behind a hub and plugged in again\n");

  /* 15. the same behind two hubs (card B: with feedback), and behind three: the card, then the hub in the middle */
  reset_world();
  dev_init(0, K_HUB, CFG_HUB, sizeof CFG_HUB, 0);
  dv[0].ports = 4;
  dev_init(1, K_HUB, CFG_HUB, sizeof CFG_HUB, 0);
  dv[1].ports = 2;
  dev_init(2, K_CARD, cfgb, sizeof CFG_B, "Async Interface");
  dv[2].uac2 = 1, dv[2].rates_ok[1] = 1, dv[2].rate = 48000, card_rate_true = 48000;
  dv[0].port_dev[2] = 1, dv[1].port_dev[1] = 2;
  root = 0, card = 2;
  mv_usbh_enable(1);
  run_task_ms(5000);
  unplug_check("two hubs", 1, 1, 2, 2);
  unplug_check("two hubs, the second hub", 0, 2, 1, 1);
  reset_world();
  for (int k = 0; k < 3; k++) {
    dev_init(k, K_HUB, CFG_HUB, sizeof CFG_HUB, 0);
    dv[k].ports = 4;
  }
  dev_init(3, K_CARD, cfgc, sizeof CFG_C, "Quad behind 3 hubs");
  dv[3].uac2 = 1, dv[3].rates_ok[1] = 1, dv[3].rate = 48000, card_rate_true = 48000;
  dv[0].port_dev[4] = 1, dv[1].port_dev[3] = 2, dv[2].port_dev[1] = 3;
  root = 0, card = 3;
  mv_usbh_enable(1);
  run_task_ms(5000);
  unplug_check("three hubs", 2, 1, 3, 3);
  unplug_check("three hubs, the hub in the middle", 0, 4, 1, 1);
  unplug_check("three hubs, the card again", 2, 1, 3, 3);
  printf("ok  card (and a hub above it) unplugged behind two and three hubs\n");

  /* 16. a silent device on port 1, a good card on port 2 of the same hub: the silent one's port is switched off
   *     before the next port is reset (never two devices at address 0), the card plays, no stale diagnosis */
  reset_world();
  dev_init(0, K_HUB, CFG_HUB, sizeof CFG_HUB, 0);
  dv[0].ports = 4;
  dev_init(1, K_CARD, cfga, sizeof CFG_A, "Mute");
  dv[1].wake_ms = 100000;
  dev_init(2, K_CARD, cfga, sizeof CFG_A, "Good Card");
  dv[2].rates_ok[0] = dv[2].rates_ok[1] = 1;
  dv[0].port_dev[1] = 1, dv[0].port_dev[2] = 2;
  root = 0, card = 2;
  mv_usbh_enable(1);
  run_task_ms(4000);
  mv_usbh_info(&inf);
  CHECK(inf.state == MV_UH_RUN && !strcmp(inf.name, "Good Card"), "silent + good card: state %u diag %u", inf.state, inf.diag);
  CHECK(!dv[0].port_en[1] && dv[0].port_en[2] && port_offs == 3, "silent port: en %d, %d disabled", dv[0].port_en[1], port_offs);
  CHECK(inf.diag == 0, "stale diag %u while the card plays", inf.diag);
  stream_check("A beside a silent device", 44100, 44100, 44, 45, 24);
  unplug_check("beside a silent device", 0, 2, 2, 1);
  printf("ok  a silent device and a good card on one hub: the silent port off, the card plays\n");

  /* 17. card B stays at 48 kHz but answers 44.1 kHz (data at 44.1 would play too high and crackle): its feedback
   * says 48 frames a millisecond, and the stream follows */
  reset_world();
  dev_init(0, K_CARD, cfgb, sizeof CFG_B, "Liar");
  dv[0].uac2 = 1, dv[0].rates_ok[1] = 1, dv[0].rate = 48000, dv[0].says = 44100;
  root = 0, card = 0;
  fm_rate = 44118.0;
  card_rate_true = 48000;
  mv_usbh_enable(1);
  run_task_ms(2700);
  mv_usbh_info(&inf);
  CHECK(inf.state == MV_UH_RUN && inf.rate == 48000, "liar: state %u rate %u, the feedback was not followed", inf.state, inf.rate);
  printf("  a card at 48 kHz that says 44.1: followed, %u feedback values\n", inf.fbn);
  printf("ok  a card that runs at another rate than it says\n");

  CHECK(addr0_clash == 0, "two devices at address 0 (%d times)", addr0_clash);
  CHECK(tx_badaddr == 0, "%d packets sent to another address than the card's", tx_badaddr);

  printf("all usbh tests passed\n");
  return 0;
}
