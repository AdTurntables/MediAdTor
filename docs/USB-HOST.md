# The USB host: the FM-1 feeding a USB sound card

## How it works

- **Bluetooth** comes unchanged from M-VAVE's library `libfm1_engine.a` (A2DP sink, clock ~44 118 Hz).
- **The USB host** is not in the library. `platform/mvave/usbh.c` takes the USB0 controller (full speed,
  MUSB-like) over from the library: device interrupts off, PHY into host mode, its own enumeration (based on
  felucca-bsp's USB MIDI host). While the host runs, `port.c` no longer calls the library's USB audio functions.
  If a computer is connected, the host is not switched on.
- **Back** to device mode only by a restart (the library cannot take the controller back): *Back to PC* in the
  menu, REC 2× on the USB details page, or off/on.
- **Enumeration** (control task in `mv_loop`): root port reset, descriptors, hubs and their ports (up to four
  levels: big hubs are often two hub chips in a row, and some interfaces have a hub of their own; hot plug by polling
  every hub port). The first device with an audio streaming OUT interface wins. A fifth hub level is not served. The
  page counts hub chips, not devices. A port whose device does not answer gets three tries (20/100/300 ms rest after
  the reset), silent ports are tried again every 2 s (5×), a device given up has its hub port disabled.
- **Format**: UAC 1 and UAC 2; 44.1 kHz preferred, else 48 kHz; the setting with the most channels (so every
  output can be chosen), then 24 before 16 bit. UAC 1 sets the rate at the endpoint, UAC 2 at the clock entity
  (a clock selector is followed). Mono cards get L+R averaged, the other channels silence. **The output pair can be
  chosen** (1/2, 3/4 …, ALL = on every pair), default 1/2; a pair the card does not have plays on 1/2.
- **A card that runs at another rate than it was set to** (a UAC 2 clock that ignores SET_CUR): if the card's
  feedback says 32 times in a row that it runs at the other rate (44.1 ↔ 48 kHz), the stream follows it.
- **FM-1 muted**: while a card plays, the FM-1's speaker and headphone output are muted (6 ms fade); when the card
  goes away, the FM-1 plays itself again. Exception: *USB level* = off (then the card gets nothing).
- **Streaming**: isochronous OUT on host EP4, one packet per 1 ms frame, served from the panel interrupt (RAM code,
  no flash calls). Asynchronous cards send feedback on EP3 (10.14/16.16).
- **A card behind a hub that is unplugged** is noticed: while it plays, the audio interrupt asks the card's hub port
  for its status every 256 packets (about 4× a second, in the gap after the packet).
- **Clock**: a 4-point Hermite resampler; a PI controller keeps the ring buffer at 192 frames (~4.4 ms) or follows
  the feedback. A 29 ms average removes the saw-tooth of the 128-frame audio blocks.
- **Latency** on top of Bluetooth: about 4–6 ms (buffer + packet) plus the sound card's own buffer.

## Hardware

The FM-1 runs on its battery and **gives no 5 V on its USB-C port**. Without VBUS practically no USB device starts.

- **A USB hub with its own power supply**: the hub's USB-C plug/cable into the FM-1, the sound card into the hub.
  Some hubs do not feed power back through their upstream port – that is fine here, the FM-1 needs no power from the
  hub, the sound card gets its 5 V from the hub.
- **Or a USB-C OTG adapter with power input** (OTG + PD/charging input).
- **Devices with their own power supply** (mixers with a USB interface, for example) still need 5 V on VBUS to start
  their USB interface – also there a powered hub or an OTG adapter with power input goes in between.
- **Full speed only** (12 Mbit/s). Devices that are high speed only (some UAC 2 interfaces) often offer no audio
  interface at full speed → the page shows `NO AUDIO`.

## The USB details page

| Line | Meaning |
|---|---|
| state | OFF · WAITING · CONNECTING · HUB ONLY · PLAYING · NO AUDIO · LOW-SPEED · COMPUTER |
| device | the card's product name (or its VID:PID while it is set up / after a failure) |
| format | UAC 1/2, rate, bits, sync type (async / adaptive / sync) |
| output | the pair, "of n channels" |
| Buffer | fill against the target (192 frames) |
| Clock | correction in ppm (typically < ±300) |
| Dropouts | buffer under- and overruns (should stay put after the start) |
| pkt / hubs / V / FB | isochronous packets sent (~1000/s), hub chips, variant, feedback values |

"Variant": whether the controller sends isochronous packets in host mode with bit 0x20 or 0x60 in TXCSR2 is not
documented. If a packet hangs for 20 ms, the firmware switches to the other variant (V1).

## Tests on the PC

- `tests/run_usbh_test.sh`: `usbh.c` against a model of the controller, hubs and several cards (UAC 1 adaptive,
  UAC 2 asynchronous with clock selector, four channels, slow devices, devices that report a wrong rate, unplugging
  behind hubs). Each streams for seconds with a sine; signal-to-noise about 80–85 dB, no underruns.
- `tests/run.sh`: the DSP (about 5.5 million checks).
- Disassembly: the interrupt path (`mv_usbh_isr` and everything below) calls RAM code only.

## Known open points

- A request that times out after 500 ms is not flushed (no FlushFIFO); a late answer could land in the next
  transfer (suspected, not seen).
- UAC 2: if reading the rate back fails, the rate is taken as accepted (the feedback check above catches the
  common case).
- A configuration descriptor above 512 bytes is cut off silently.
- On real hardware still to confirm: unplugging behind a hub, the output pair on multi-output cards.
