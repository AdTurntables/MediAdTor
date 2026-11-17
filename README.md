# FM1 BT DSP – Bluetooth-Audioempfänger mit DSP für den M-VAVE FM-1

Custom Firmware, die den M-VAVE FM-1 in einen Bluetooth-Audioempfänger mit digitaler Klangbearbeitung verwandelt.
Der FM-1 erzeugt dabei **keine eigenen Töne**: kein Synthesizer, keine Samples, keine MIDI-Klangerzeugung.

```
Handy/Tablet/PC ──Bluetooth A2DP (SBC)──▶ FM-1 ──▶ Eingangsgain ─▶ 5-Band-EQ ─▶ Ausgangsgain ─▶ Limiter
                                                                                                  │
                                       3,5-mm-Ausgang ◀── MASTER-Knopf ◀────────────────────────┤
                                       USB-C (Computer nimmt auf, USB Audio Class) ◀─────────────┘
```

Basis: [foma](https://github.com/konsumer/foma) (Plattform „mvave“ = offizielles M-VAVE-FM1-SDK aus
[fm1_open](https://github.com/m-vave/fm1_open)); dieses Repo ist ein Branch `btdsp` darauf.

## Status auf einen Blick

| Funktion | Quellcode | Kompiliert | Simulation / Host-Test | Auf echter FM-1-Hardware |
|---|---|---|---|---|
| BT-Audioempfang (A2DP Sink über SDK) | ✅ | ✅ | ⚠️ nur simulierte Quelle im Emulator | ❌ nicht getestet |
| Analoger 3,5-mm-Ausgang (24 Bit, MASTER-Knopf) | ✅ | ✅ | ⚠️ Emulator (Browser-Audio) | ❌ nicht getestet |
| USB-Audio-Ausgang (FM-1 als Aufnahmequelle am PC) | ✅ | ✅ | ❌ (Emulator hat kein USB) | ❌ nicht getestet |
| Parametrischer 5-Band-EQ (Fixed Point) | ✅ | ✅ | ✅ Host-Tests (5,5 Mio. Prüfungen) + Emulator | ❌ nicht getestet |
| Klick-freies Umschalten (Glide + Überblendung) | ✅ | ✅ | ✅ Host-Tests | ❌ |
| Eingangs-/Ausgangsgain, Auto-Headroom, Limiter | ✅ | ✅ | ✅ Host-Tests | ❌ |
| Peak-Meter, Clip-Anzeige, Gain-Reduction | ✅ | ✅ | ✅ Emulator | ❌ |
| Profile FLAT/WARM/BRIGHT/BASS/VOCAL/CUSTOM + 16 Speicherplätze | ✅ | ✅ | ✅ Emulator inkl. Neustart | ❌ |
| UI: Home, EQ-Kurve, Profile, Einstellungen, Systeminfo | ✅ | ✅ | ✅ Emulator | ❌ |
| CPU-/Underrun-Diagnose (Systeminfo) | ✅ | ✅ | ⚠️ im Emulator ohne Aussagekraft | ❌ |

**Wichtig:** Es wurde nichts auf echter Hardware getestet. Die Firmware-Datei ist gebaut und statisch geprüft
(siehe [Testbericht](docs/TESTBERICHT.md)); der Hardware-Test ist der nächste Schritt – Anleitung in
[docs/TESTBERICHT.md](docs/TESTBERICHT.md#3-testplan-für-die-echte-fm-1-hardware).

## Schnellstart

| | |
|---|---|
| Firmware-Datei | [`dist/fm1-bt-dsp-0.1.fwsc`](dist/fm1-bt-dsp-0.1.fwsc) (SHA-256 `0ef8ebe7…02d5`, siehe Testbericht) |
| Bauen | `./build.sh` (Linux/WSL mit Docker) – Details: [docs/BUILD_FLASH_RESTORE.md](docs/BUILD_FLASH_RESTORE.md) |
| Tests | `./tests/run.sh` |
| Flashen | über die foma-Webseite (Tab *Install*, Chrome/Edge, WebMIDI) – [Anleitung](docs/BUILD_FLASH_RESTORE.md#3-flashen) |
| Zurück zur Originalfirmware | Tab *Rescue* bzw. M-VAVE Workbench – [Anleitung](docs/BUILD_FLASH_RESTORE.md#4-wiederherstellung-der-originalfirmware) |

Im Alltag: FM-1 einschalten → am Handy nach Bluetooth-Geräten suchen und den FM-1 koppeln → Musik starten.
Der Klang lässt sich mit dem PRESETS-Encoder durch die Profile schalten, PLAY schaltet A/B gegen das
unbearbeitete Signal.

## Dokumentation

- [docs/TECHNIK.md](docs/TECHNIK.md) – Bestandsaufnahme (Hardware, SDK, verifizierte APIs), Signalweg, Bluetooth, USB-Audio, Equalizer, Ressourcen
- [docs/BEDIENUNG.md](docs/BEDIENUNG.md) – Tastenbelegung, Bildschirme, Soundprofile
- [docs/BUILD_FLASH_RESTORE.md](docs/BUILD_FLASH_RESTORE.md) – Toolchain, Bauen, Flashen, Wiederherstellung
- [docs/TESTBERICHT.md](docs/TESTBERICHT.md) – was tatsächlich geprüft wurde, und der Testplan für die Hardware
- [docs/FOMA_README.md](docs/FOMA_README.md) – die README der foma-Basis

## Projektstruktur

```
src/dsp.c, dsp.h        Fixed-Point-DSP: Biquad-Design (CORDIC), EQ-Kette, Glide/Überblendung, Limiter, EQ-Kurve
src/dsp_tables.h        generierte Konstanten (tools/gen_dsp_tables.py)
src/main.c              audio() (Signalweg), Bluetooth-Verwaltung, Einstellungen/Profile, setup()/loop()
src/ui.c                Bildschirme und Bedienung
src/presets.c           Werks-Soundprofile
src/app.h               gemeinsame Typen
tests/test_dsp.c        Host-Tests gegen eine Double-Precision-Referenz
platform/               foma-Plattform (minimal erweitert, siehe docs/TECHNIK.md §7)
tools/build.py          foma-Build (+ Option hires_out)
dist/                   gebaute Firmware
```

## Lizenz

GPL-3.0-only wie foma. `platform/mvave` ist M-VAVEs Code (GPLv3 mit SDK-Linking-Exception, die Bibliothek
unter deren Binärlizenz, nur für FM-1-Geräte). Privates, nicht-kommerzielles Projekt. Flashen auf eigenes Risiko.
