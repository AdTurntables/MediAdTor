# FM1 BT USB – Bluetooth-zu-USB-Soundkarte-Brücke für den M-VAVE FM-1

Custom Firmware für den M-VAVE FM-1: Der FM-1 empfängt Audio vom Handy per **Bluetooth (A2DP)** und gibt es
über seinen **USB-C-Anschluss als USB-Host** an eine **USB-Soundkarte** weiter (direkt oder über einen USB-Hub mit
Netzteil). Der 3,5-mm-Ausgang spielt weiter mit, der EQ/Limiter der Vorgängerfirmware FM1 BT DSP bleibt im Signalweg.

```
Handy ──Bluetooth A2DP──▶ FM-1 ──▶ EQ ─▶ Limiter ─┬─▶ 3,5-mm-Ausgang
                                                   └─▶ Resampler (44,1 → 44,1/48 kHz, Nachregelung)
                                                         └─▶ USB-C (Host, Full-Speed) ─▶ [Hub mit Netzteil] ─▶ USB-Soundkarte
```

Basis: FM1 BT DSP (`03_Controller-fuer-MPC/fm1/fm1-btdsp`, foma-Branch `btdsp`), hier Branch `btusb`.
Der USB-Host-Teil stammt aus [felucca-bsp](https://github.com/hugelton/felucca-bsp) (MPL-2.0, siehe LICENSING.md).

## Status

| Funktion | PC-Modelltest | Emulator | Echter FM-1 |
|---|---|---|---|
| USB-Host einschalten, Computer-Erkennung (dann verweigert) | ✅ | ✅ (nur Anzeige) | ❌ offen |
| Aufzählen direkt und hinter einem Hub (1 Ebene, Hot-Plug) | ✅ | – | ❌ offen |
| UAC1 (adaptiv/synchron) und UAC2 (asynchron mit Feedback), 44,1/48 kHz, 16/24 Bit | ✅ | – | ❌ offen |
| Iso-Streaming, Nachregelung (±1,5 %), Rauschabstand 80–85 dB im Modell | ✅ | – | ❌ offen |
| USB-Seite (Status, Gerät, Format, Puffer, Fehler) | – | ✅ | ❌ offen |
| Zurück zu Computer-USB per Neustart (REC 2×) | – | – | ❌ offen |

**Auf echter Hardware ist nichts getestet.** Testplan: [docs/USB-HOST.md](docs/USB-HOST.md#testplan-am-gerät).

## Schnellstart

| | |
|---|---|
| Firmware-Datei | [`dist/fm1-bt-usb-0.1.fwsc`](dist/fm1-bt-usb-0.1.fwsc) (SHA-256 `f50303cc…5ad5`) |
| Bauen | `./fm1 build` (Docker, aus WSL) |
| Tests | `./tests/run.sh` (DSP), `./tests/run_usbh_test.sh` (USB-Host-Modell) |
| Flashen | foma-Webseite, Tab *Install* (Chrome/Edge) – [Anleitung](docs/BUILD_FLASH_RESTORE.md#3-flashen) |
| Zurück zur Originalfirmware | Tab *Rescue* bzw. M-VAVE Workbench |

Bedienung: GLO → *Einstellungen* → *USB-Soundkarte* (oder GLO zweimal) öffnet die Seite **USB-SOUNDKARTE**.
Computer abziehen, Hub/Soundkarte anstecken, **SEL** schaltet den USB-Host ein (nochmal SEL = neu verbinden).
**REC 2×** startet den FM-1 neu und gibt den USB-Anschluss wieder dem Computer.

## Dokumentation

- [docs/USB-HOST.md](docs/USB-HOST.md) – USB-Host: Aufbau, Hardware, Testplan, offene Punkte
- [docs/TECHNIK.md](docs/TECHNIK.md), [docs/BEDIENUNG.md](docs/BEDIENUNG.md), [docs/TESTBERICHT.md](docs/TESTBERICHT.md) – von FM1 BT DSP (EQ, Bluetooth, Bedienung)
- [docs/BUILD_FLASH_RESTORE.md](docs/BUILD_FLASH_RESTORE.md) – Bauen, Flashen, Wiederherstellung
- [docs/FOMA_README.md](docs/FOMA_README.md) – die README der foma-Basis

## Lizenz

GPL-3.0-only wie foma; `platform/mvave/usbh.c` ist MPL-2.0 (felucca-bsp). `platform/mvave` ist M-VAVEs Code
(GPLv3 mit SDK-Linking-Exception, die Bibliothek unter deren Binärlizenz, nur für FM-1-Geräte).
Privates, nicht-kommerzielles Projekt. Flashen auf eigenes Risiko.
