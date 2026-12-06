/* SPDX-License-Identifier: MPL-2.0 */
/* usbh.c built for the PC (tests/usbh_test.c): the SDK and the registers are the test's */
#pragma once
#include <stdint.h>
#include "bridge.h"

#define FM1_AUDIO_CODE
#define CSYNC() ((void)0)
#define SSYNC() ((void)0)
volatile uint32_t *hw_reg(uint32_t a);
#define R32(a) (*hw_reg(a))
uint32_t fm1_millis(void);
void fm1_device_delay(unsigned ms);
int fm1_device_usb_connected(void);
static void sie_wr(uint32_t r, uint32_t v);
static uint32_t sie_rd(uint32_t r);
