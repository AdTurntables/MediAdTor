# MediAdTor – low-latency Bluetooth bridge for the M-VAVE FM-1

[Deutsch](README.de.md)

<p align="center"><img src="docs/logo.png" alt="MediAdTor" width="640"></p>

> **Beta.** This firmware is still in beta. It runs on real FM-1s, but not every sound card and hub has been
> tried, and things may still change. Back up your FM-1 before flashing – the way back to the original firmware is
> described below.

## Download & install

**Current version: 0.6 beta** – two ways to get it onto your FM-1:

- **In the browser (easiest):** open the installer page **[adturntables.github.io/MediAdTor](https://adturntables.github.io/MediAdTor/)** in
  Chrome or Edge, connect the FM-1 over USB-C and press **Install**. Nothing to download.
- **As a file:** download [`mediadtor-0.6.fwsc`](https://github.com/AdTurntables/MediAdTor/releases/download/v0.6-beta/mediadtor-0.6.fwsc) from the [Releases](https://github.com/AdTurntables/MediAdTor/releases) and install it with the
  M-VAVE Workbench like an official update.

Back up your projects, presets and samples with the M-VAVE Workbench first (see the Quick start below).

## What is this about?

The M-VAVE FM-1 has become well known because you can build your own firmware for it quite easily. But it has
another strength that is easy to miss: **its Bluetooth audio arrives fast.**

Making music or DJing over Bluetooth has always been hard – the delay between touching the screen and hearing the
result was simply too long. This firmware puts the FM-1's Bluetooth connection first and turns the FM-1 into a
**wireless go-between**: your phone or tablet on one side, your speakers, amplifier or sound card on the other.

For example: lie on the sofa with your phone, open a DJ app, and send the sound **without a cable** to the
amplifier – the FM-1 sits at the amplifier, connected either

- with its **3.5 mm output** (line out), or
- over **USB-C to a USB sound card** (through a powered hub).

The delay is low enough to mix and play with.

## Two ways to connect

**A – line out:** the simplest setup, a 3.5 mm cable from the FM-1 to your amp or active speakers.

<p align="center"><img src="docs/setup-line-out.png" alt="Setup A: phone → Bluetooth → FM-1 → 3.5 mm cable → amp" width="800"></p>

**B – USB sound card:** the FM-1 drives a USB sound card through a powered hub – for better outputs or more
channels.

<p align="center"><img src="docs/setup-usb-card.png" alt="Setup B: phone → Bluetooth → FM-1 → USB-C → powered hub → sound card → amp" width="800"></p>

## How it works

Custom firmware for the M-VAVE FM-1. The FM-1 receives audio from your phone over **Bluetooth (A2DP)** and plays
it through a **USB sound card** plugged into its USB-C port – the FM-1 acts as the **USB host**. The card can sit
on a powered USB hub, also behind several hubs (big hubs are often two hub chips in a row, and some interfaces
have a hub of their own). While a card plays, the FM-1's own speaker and headphone output are muted. On cards
with more than two outputs you pick the output pair (1/2, 3/4 … or ALL). A 5-band EQ and a look-ahead limiter
sit in the signal path.

```
Phone ──Bluetooth A2DP──▶ FM-1 ──▶ EQ ─▶ Limiter ─┬─▶ 3.5 mm output (muted while a card plays)
                                                   └─▶ resampler (44.1 → 44.1/48 kHz, clock tracking)
                                                         └─▶ USB-C (host, full speed) ─▶ [powered hub] ─▶ USB sound card
```

The screens are in **English**; **German** can be chosen in the menu (GLO → *Language/Sprache*).

## What you need

- An M-VAVE FM-1.
- A **USB hub with its own power supply** (or a USB-C OTG adapter with power input). The FM-1 runs on its battery
  and **does not supply 5 V** on its USB-C port; without 5 V no USB device starts up – this includes sound cards
  and mixers that have their own power supply.
- A **USB audio class** sound card (UAC 1 or UAC 2) that works at **full speed** (12 Mbit/s). 44.1 or 48 kHz,
  16 or 24 bit, any number of channels.

Tested on real hardware: Roland S-1 and Behringer UMC204HD, each behind a powered hub.

## Quick start

1. **Back up** projects, presets and samples of the original firmware with the M-VAVE Workbench (this firmware
   keeps its settings in the user partition).
2. **Install** the firmware: on the [installer page](https://adturntables.github.io/MediAdTor/), or [`mediadtor-0.6.fwsc`](https://github.com/AdTurntables/MediAdTor/releases/download/v0.6-beta/mediadtor-0.6.fwsc) with the
   M-VAVE Workbench (see [Download & install](#download--install)).
3. Switch the FM-1 on. The home screen shows the way of the sound as three stations –
   **Phone → FM-1 → Card** – and below it, big, the **next step**. **SEL** does it:
   1. `BLUETOOTH` *connect*: SEL starts Bluetooth. (After power-on the radio stays off until you press SEL, so the
      FM-1 does not pull your phone away from another device.) Pair your phone with **MediAdTor**.
      (A phone that knew the FM-1 as "FM1 Community": remove it there and pair again.)
   2. Unplug the computer, plug in the powered hub with the sound card.
   3. `USB CARD` *start*: SEL switches the USB host on. The card is found and set up, the screen says `PLAYING`.
4. Start music on the phone. With a multi-output card, **KNOB1** (or OCT−/OCT+) picks the output pair right on
   the home screen.

**Back to the computer:** the USB port belongs to the sound card until the FM-1 restarts. *Back to PC* in the menu
(SEL 2×), REC 2× on the *USB details* page, or switching the FM-1 off and on gives it back to the computer.

All controls, screens and settings: [docs/USAGE.md](docs/USAGE.md).

## Status

| Feature | PC model test | Emulator | Real FM-1 |
|---|---|---|---|
| USB host on, a computer on the port is detected (host refused) | ✅ | ✅ | ✅ |
| Sound card behind a powered hub (Roland S-1, Behringer UMC204HD) | ✅ | – | ✅ |
| Back to computer USB by restart | – | – | ✅ |
| Guided home screen, Bluetooth only after SEL | – | ✅ | ✅ |
| Card follows its real rate (44.1 ↔ 48 kHz) from its feedback | ✅ | – | ✅ (UMC204HD) |
| Up to four hub levels, hot plug | ✅ | – | partly |
| Output pair (1/2, 3/4 …, ALL) | ✅ | ✅ | open |
| Unplugging a card behind a hub is noticed | ✅ | – | open |
| English / German screens, Bluetooth name "MediAdTor" | – | ✅ | ✅ |

## Limits

- **Full speed only.** Devices that offer their audio interface only at high speed (some UAC 2 interfaces) show
  `NO AUDIO` – that cannot be solved in firmware, the FM-1's USB port is full speed.
- Low-speed devices are not served. At most four hub levels.
- The USB port goes back to device mode (computer) only by a restart.
- Extra latency on top of Bluetooth: about 4–6 ms plus the sound card's own buffer.

## Building

Needs Docker (Linux, macOS, or Windows with WSL2):

```bash
./fm1 build                 # → build/mediadtor-<version>.fwsc and build/web/ (emulator + installer)
./fm1 dev                   # the same, served on http://localhost:8000, rebuilt on save
./tests/run.sh              # DSP host tests
./tests/run_usbh_test.sh    # USB host against a model of the controller, hubs and cards
```

Details: [docs/BUILD_FLASH_RESTORE.md](docs/BUILD_FLASH_RESTORE.md). How the USB host works:
[docs/USB-HOST.md](docs/USB-HOST.md).

## Project layout

| Path | What |
|---|---|
| `src/` | the application: signal path and settings (`main.c`), screens (`ui.c`), DSP (`dsp.c`), factory profiles |
| `platform/mvave/usbh.c` | the USB host: enumeration, hubs, UAC 1/2, isochronous streaming, resampler, clock tracking |
| `platform/mvave/` | the M-VAVE SDK platform (port to M-VAVE's binary SDK) |
| `platform/web.c`, `web/` | the browser emulator and the installer page |
| `tests/` | host tests (DSP, USB host model) |
| `tools/` | build and packaging scripts |

## Credits and license

Built on [foma](https://github.com/konsumer/foma) (David Konsumer), which brings the toolchain, the M-VAVE SDK
platform, the emulator and the installer. The USB host is based on the USB MIDI host of
[felucca-bsp](https://github.com/hugelton/felucca-bsp) (Leo Kuroshita, Hügelton Instruments; with Adrien Tibi and
Kerem Kilic, ported from Melodee). Bluetooth audio comes from M-VAVE's SDK
([m-vave/fm1_open](https://github.com/m-vave/fm1_open)). foma itself carries work of
[Felucca](https://github.com/hugelton/Felucca), [SLOOP](https://github.com/isod89/sloop-fm1) (isod89),
[Dinghy](https://github.com/zvenson/dinghy) (zvenson), [X0X](https://github.com/charlesvestal/fm1-x0x) and
[fm1-base](https://github.com/charlesvestal/fm1-base) (Charles Vestal), the BLE stack of
[Optimist](https://github.com/w0ts/optimist) (Henri David) and the reverse engineering of
[aroum/fm1-custom-fw](https://github.com/aroum/fm1-custom-fw). Font: Terminus (SIL OFL 1.1). Thank you all.
Who wrote what, file by file: [LICENSING.md](LICENSING.md).

GPL-3.0-only (`LICENSE`). `platform/mvave/usbh.c` and its tests are MPL-2.0. `platform/mvave` contains M-VAVE's
code: GPLv3 with M-VAVE's SDK linking exception; the binary SDK library `libfm1_engine.a` is under M-VAVE's own
terms (FM-1 devices only). All details: [LICENSING.md](LICENSING.md), `platform/mvave/LICENSE.md`,
`platform/mvave/THIRD_PARTY.md`.

"M-VAVE" and "FM-1" belong to their owners. This project is not made or endorsed by M-VAVE.
**Flashing is at your own risk.** The way back to the original firmware is described in
[docs/BUILD_FLASH_RESTORE.md](docs/BUILD_FLASH_RESTORE.md#4-restoring-the-original-firmware).
