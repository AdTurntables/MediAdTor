# Building, flashing, restoring

## 1. Toolchain

| Part | Version |
|---|---|
| Docker image | `konsumer/foma-toolchain@sha256:722764b0fa28f2e19b53a001acc5b9c26af026b53c9b59ec89e4c078780bd42b` |
| in it: JieLi Linux toolchain | `jieli-linux-toolchains-20260730.1`, PI32v2 clang 4.0.1 (`-target pi32v2 -mcpu=r3`) |
| M-VAVE FM1 SDK | fm1_open V14 (`4d266850f8a4…`), vendored in `platform/mvave/sdk` |
| foma base | `885100f` |
| compiler flags (mvave) | `tools/build.py: MV_FLAGS` (`-O2 -fwrapv -ffunction-sections -fdata-sections`; `src/ui.c` with `-Os`, the flash is nearly full) |
| host tests | the Docker image's clang (x86-64) |

Any Linux machine with Docker works; on Windows use WSL2 with Docker.

## 2. Building

```bash
./fm1 build
```

Result: `build/mediadtor-<version>.fwsc` (firmware package, M-VAVE format) and `build/web/` (browser emulator +
installer). The output shows how much of the flash and RAM is used (the image has to fit 443 KiB).

```bash
./tests/run.sh             # DSP
./tests/run_usbh_test.sh   # USB host model
```

After a build, `tools/check_symbols.sh` (in the container) checks that the app code needs no soft-float or 64-bit
division routines:

```bash
docker run --rm -v "$PWD:/work" konsumer/foma-toolchain sh /work/tools/check_symbols.sh
```

Configuration: `firmware.json` (`"platform": "mvave"`, options `bluetooth`, `usb_audio`, `hires_out` on;
`trs_midi`, `midi_clock` off).

## 3. Flashing

> First: **back up projects, presets and samples of the original firmware with the M-VAVE Workbench.** This
> firmware keeps its settings at the start of the user partition, which the original firmware uses for its data.
> Charge the battery.

**M-VAVE Workbench:** the firmware is a normal M-VAVE package – install `mediadtor-0.6.fwsc` (from the
[Releases](https://github.com/AdTurntables/MediAdTor/releases), or your own build from `build/`) like an official update.

**Installer page** (WebMIDI, Chrome or Edge): the current release is always on
**https://adturntables.github.io/MediAdTor/** – open it, connect the FM-1 and press **Install**. To test your own build locally:

1. Serve `build/web/` (`./fm1 dev`, or `python3 -m http.server 8765 --directory build/web`) and open it in
   Chrome/Edge (WebMIDI needs `localhost` or HTTPS).
2. Close other programs that use the FM-1's MIDI port.
3. Connect the FM-1 over USB-C, tab **Install** → **Install** (installs `build/web/firmware.fwsc`; another file:
   choose it + **Install this file**). The update runs in two steps (check mode, then the OTA loader; the device
   reconnects as `ota-FM-1` in between).
4. If it stops: open the page again and repeat, or tab **Rescue → Finish with this project's firmware** – the FM-1
   waits in update mode.

**Command line:** `python3 tools/flash.py mediadtor-0.6.fwsc` (the FM-1 connected over USB).

M-VAVE's updater is part of the SDK library and stays unchanged: with this firmware too the FM-1 takes updates over
USB MIDI. Bootloader and flash layout are not changed.

## 4. Restoring the original firmware

1. **The normal way:** [installer page](https://adturntables.github.io/MediAdTor/), tab **Rescue**: choose M-VAVE's FM-1 V15 file (`FM-1.fwsc`,
   linked on the page; the same file as `FM-1_015.fwsc`), then **Install the official
   firmware**. It is also in the official repository [m-vave/fm1_open](https://github.com/m-vave/fm1_open) under
   `sdk/firmware/` (SHA-256 `db1642b2b6fa5c2cccb11ffd13878068bb28601678d3644049f99dc40e7edb8a` – the page checks
   exactly this hash). Or the M-VAVE Workbench with the current official firmware.
2. Then restore your projects/presets with the Workbench.
3. **Emergency** (the FM-1 does not start, no MIDI port): the mask ROM mode `WL82 UBOOT1.00` (USB mass storage ID
   `4C4A:8057`) – see
   [aroum/fm1-custom-fw REVERSE_ENGINEERING.md §1.3](https://github.com/aroum/fm1-custom-fw/blob/main/REVERSE_ENGINEERING.md)
   (jl-uboot-tool / MvaveFM1Unbricker; **never** write `0x0000–0x3FFF`, the app starts at `0x4000`). The installer
   page (tab Rescue) describes this way too.

Note: on the "mvave" platform there is **no** OCT− rescue mode (that belongs to the Felucca platform); the ways back
are M-VAVE's updater, the Workbench and the boot ROM.
