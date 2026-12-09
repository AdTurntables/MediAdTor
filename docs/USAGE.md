# Usage

[Deutsch](BEDIENUNG.md)

## Buttons and knobs

| Control | What it does (everywhere) |
|---|---|
| **HOME** | home screen (there **SEL** walks you through the steps, see below) |
| **EDIT** | equalizer |
| **FX** | sound profiles |
| **GLO** | menu; GLO again: USB details; again: system info (and back) |
| **PLAY** | bypass on/off (A/B). LED on = DSP working, LED off = unprocessed |
| **REC** | reset peaks, clip and dropout counters (on the USB details page: REC 2× = restart, port back to the computer) |
| **SAVE** | save everything now (on the profiles screen: store the current EQ in the slot under the cursor) |
| **PRESETS** encoder | previous / next profile (empty slots are skipped) |
| **MASTER** knob | volume of the 3.5 mm output (exactly 0 dB at the end stop) |
| LEDs of the first 5 keys | which EQ bands are on |

The footer of every screen shows the keys that do something there.

### Equalizer (EDIT)

| Control | What it does |
|---|---|
| SELECT, ALGORITHM, OCT− / OCT+ | pick the band (1 LOW … 5 HIGH) |
| KNOB1 | frequency (≈ 3 % a detent, turning fast goes further) |
| KNOB2 | gain (0.5 dB a detent, ±12 dB) |
| KNOB3 | Q (≈ 6 % a detent) |
| KNOB4 | filter type: peak, low shelf, high shelf, high pass, low pass |
| SEL | the selected band on/off |
| the first 5 keys (from the left, black ones counted) | pick band 1–5 and switch it on/off |

Every change marks the profile with `*` (modified). It is stored in a profile only with SAVE on the profiles
screen; as "current EQ" it survives a restart anyway (see *Auto save*).

### Lists (FX, GLO)

SELECT or OCT−/OCT+ moves the cursor, **SEL** picks or switches, **KNOB1** or **ALGORITHM** changes a value.

## Screens

Every screen has its colour in the title: Home blue, Equalizer orange, Profiles purple, USB details green.

**Home (HOME):** at the top the way of the sound as three stations – **Phone** → **FM-1** → **Card**. A station
turns green when it works; the line between turns green once sound flows. Below, a big field shows the
**next step** – **SEL** does it:

| Field | Meaning | SEL |
|---|---|---|
| `BLUETOOTH` connect (blue, "Step 1 of 2") | after power-on: the radio is still off, the phone stays with its other device | starts Bluetooth |
| `BT OFF` | Bluetooth is switched off in the menu | switches it on |
| `PAIRING` | choose "MediAdTor" on the phone | starts the USB card already |
| `USB CARD` start (orange, "Step 2 of 2") | Bluetooth is up; until the card plays, the sound comes from the headphone output | switches the USB host on |
| `SEARCHING` / `CONNECTING` (yellow) | looking for hub and card, with the number of hubs found | searches again |
| `NO AUDIO` / `LOW-SPEED` (red) | the card cannot be used; the line names VID:PID, hub level, port and the step that failed | searches again (GLO 2× = details) |
| `COMPUTER` (red) | the USB port is connected to a computer | after unplugging: starts the card |
| `READY` (green frame) | the card runs, nothing plays on the phone | USB details |
| `PLAYING` (green) | everything runs; above: sample rate and bits, below: card and output | USB details |

Below the field: level In/Out (−48…0 dBFS; green, yellow from −6 dB, red from −1 dB), limiter gain reduction (GR),
`CLIP`, volume – or a line of help for the step. With a card that has more than two outputs, **KNOB1** (or
OCT−/OCT+) picks the output pair right here. Top right: the profile (`*` = modified) or `Bypass`.

**Equalizer:** the frequency response (20 Hz–20 kHz, grid at 0/±6/±12 dB) with coloured band markers (filled = on,
outline = off, white frame = selected); below: the bands, frequency, gain, Q; the type is in the title bar. With
bypass or the EQ off, the curve is grey.

**Profiles:** Flat, Warm, Bright, Bass, Vocal (factory, read only), Custom, User 01–16. `loaded` = the profile in
use, `*` = modified since, `empty` = unused slot.

**USB details:** state, device name, format (UAC, rate, bits, sync type), the output pair as three big fields,
buffer fill, clock correction in ppm, dropouts, packets sent, hub chips, variant and feedback values. While
searching or after a failure: the hub chain (FM → H1 → H2 …), the device's VID:PID and where it stopped (hub level,
port, step). **KNOB1**/SELECT/ALGORITHM/OCT pick the output pair, **SEL** reconnects, **REC 2×** restarts.

**System:** firmware, uptime, DSP load per block (budget 2902 µs), peak time and the SDK's audio peak, Bluetooth
connections/drops and diagnostics, dropouts, clips, battery ADC (raw, not calibrated), profiles used and save state.

## Menu (GLO)

| Item | Values | Notes |
|---|---|---|
| Language/Sprache | English / Deutsch | the screens' language (kept on factory reset) |
| Bluetooth | on/off | off disconnects and stops being visible |
| BT at power-on | ask / at once | `ask` (default): after power-on the radio stays off until SEL on the home screen; `at once`: Bluetooth starts with the FM-1 |
| USB details | SEL | the sound card page |
| Source | Bluetooth / USB / BT + USB | USB = a computer plays into the FM-1 over USB |
| Limiter | off / 0.0 / −0.5 / −1.0 / −3.0 dB | ceiling of the look-ahead limiter |
| Auto headroom | on/off | lowers the input by the EQ's highest boost (no clipping) |
| Equalizer | on/off | EQ off; gains and limiter stay (PLAY = bypass switches everything off) |
| Input | −12 … +12 dB | before the EQ |
| Output | −24 … +6 dB | after the EQ, before the limiter |
| USB level | fixed / as master / off | what the sound card gets (and what a computer records): `fixed` before the MASTER knob, `as master` after it, `off` nothing (the FM-1 keeps playing itself) |
| Auto save | on/off | saves 5 s after the last change, but only while **no** music plays (writing the flash makes ~50 ms of silence) |
| Save now | SEL | at once |
| Restart BT | SEL | radio off and on again after 1.5 s (e.g. to pair another phone) |
| System | SEL | system info |
| Back to PC | SEL 2× | saves and restarts – the USB port belongs to the computer again |
| Factory reset | SEL 2× | everything back to the defaults, user profiles included |

"SEL 2×": the second SEL has to come within 4 seconds.

## Factory profiles

Gains are moderate on purpose; with auto headroom the loudness stays about the same.

| Profile | Band 1 | Band 2 | Band 3 | Band 4 | Band 5 |
|---|---|---|---|---|---|
| Flat | low shelf 80 Hz 0 dB | peak 250 Hz 0 dB | peak 1 kHz 0 dB | peak 3.5 kHz 0 dB | high shelf 10 kHz 0 dB |
| Warm | low shelf 120 Hz +3 dB | peak 300 Hz +1 dB Q 0.8 | – | peak 3.5 kHz −1.5 dB | high shelf 9 kHz −2 dB |
| Bright | – | peak 300 Hz −1 dB | – | peak 4 kHz +2.5 dB Q 0.9 | high shelf 10 kHz +4 dB |
| Bass | low shelf 100 Hz +6 dB | peak 250 Hz −1.5 dB Q 1.2 | – | – | – |
| Vocal | high pass 100 Hz | peak 300 Hz −2 dB | peak 2.5 kHz +3 dB | peak 5 kHz +1.5 dB Q 2 | high shelf 12 kHz −1.5 dB |

(Shelves Q 0.71, peaks Q 1.0 unless given.) Only parameters are stored: the whole settings file is about 0.8 KiB.

## Troubleshooting

| You see | Try |
|---|---|
| `SEARCHING`, no card found | the hub needs its own power supply; plug the card straight into the first hub |
| `NO AUDIO` | the card offers no audio output at full speed (high-speed-only interface) – not solvable in firmware |
| `LOW-SPEED` | the device is a low-speed device (keyboards, mice), not a sound card |
| `COMPUTER` | unplug the computer, then SEL |
| crackles or dropouts | USB details: watch *Dropouts* and *Clock*; report them together with the card's name |
| the FM-1 does not start | M-VAVE Workbench or the installer's *Rescue* tab, see [BUILD_FLASH_RESTORE.md](BUILD_FLASH_RESTORE.md#4-restoring-the-original-firmware) |
