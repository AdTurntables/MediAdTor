# Bauen, Flashen, Wiederherstellen

## 1. Toolchain (reproduzierbar)

| Komponente | Version |
|---|---|
| Docker-Image | `konsumer/foma-toolchain@sha256:722764b0fa28f2e19b53a001acc5b9c26af026b53c9b59ec89e4c078780bd42b` |
| darin: JieLi-Linux-Toolchain | `jieli-linux-toolchains-20260730.1`, PI32v2 clang 4.0.1 (`-target pi32v2 -mcpu=r3`) |
| M-VAVE FM1 SDK | fm1_open V14 (`4d266850f8a4…`), vendort in `platform/mvave/sdk` |
| foma-Basis | `885100f` (Branch `btdsp` in diesem Repo) |
| Compiler-Flags (mvave) | `tools/build.py: MV_FLAGS` (u. a. `-O2 -fwrapv -ffunction-sections -fdata-sections`) |
| Host-Tests | clang des Docker-Images (x86-64), `-std=c11 -O2 -Wall -Wextra` |

Gebaut wurde unter Windows 11 mit WSL2 (Ubuntu) und Docker in WSL. Jede Linux-Maschine mit Docker geht genauso.

## 2. Bauen

```bash
./build.sh
```

Ergebnis: `build/fm1-bt-dsp-0.1.fwsc` (Firmware-Paket, M-VAVE-Format, Identität `FM-1_8000001`) und
`build/web/` (Browser-Emulator + Installer). Die Ausgabe nennt Flash- und RAM-Belegung.

```bash
./tests/run.sh
```

Host-Tests des DSP-Kerns (siehe Testbericht).

Nach einem Build prüft `tools/check_symbols.sh` (im Container), dass der App-Code keine Soft-Float- oder
64-Bit-Divisionsroutinen braucht:

```bash
docker run --rm -v "$PWD:/work" konsumer/foma-toolchain sh /work/tools/check_symbols.sh
```

Tabellen neu erzeugen (nur bei Änderung von Abtastrate/Tabellengrößen): `python3 tools/gen_dsp_tables.py`.

Konfiguration: `firmware.json` (`"platform": "mvave"`, Optionen `bluetooth`, `usb_audio`, `hires_out` an;
`trs_midi`, `midi_clock` aus).

## 3. Flashen

> Vorher: **Projekte, Presets und Samples der Originalfirmware mit der M-VAVE Workbench sichern.** Diese
> Firmware speichert ihre Einstellungen am Anfang der Nutzerpartition, die die Originalfirmware für ihre Daten
> verwendet. Akku laden bzw. USB-Strom sicherstellen.

Der Installer ist foma's Webseite (WebMIDI, Chrome oder Edge; unter Windows geht `tools/flash.py` laut foma
noch nicht):

1. `build/web/` ausliefern, z. B. `python -m http.server 8765 --directory build/web` und
   `http://localhost:8765` in Chrome/Edge öffnen (WebMIDI braucht `localhost` oder HTTPS).
2. Andere Programme schließen, die den MIDI-Port des FM-1 benutzen.
3. FM-1 per USB-C verbinden, Tab **Install** → Button **Install** (installiert `build/web/firmware.fwsc`;
   eine andere Datei: Dateiauswahl + **Install this file**). Das Update läuft in zwei
   Schritten (Prüfmodus, dann OTA-Loader, Gerät meldet sich dazwischen als `ota-FM-1` neu an).
4. Bricht es ab: Seite erneut öffnen, Install wiederholen bzw. Tab **Rescue → Finish with this project's firmware** – der FM-1
   wartet im Update-Modus.

Alternativ: M-VAVEs Workbench (die Firmware ist ein normales M-VAVE-Paket) oder auf macOS/Linux
`python3 tools/flash.py dist/fm1-bt-dsp-0.1.fwsc`.

Der M-VAVE-Updater ist Teil der SDK-Bibliothek und bleibt unverändert: auch mit dieser Firmware nimmt der FM-1
Updates über USB-MIDI an (Rückweg ist erhalten). Bootloader und Flash-Layout werden nicht verändert.

## 4. Wiederherstellung der Originalfirmware

1. **Normalweg:** foma-Webseite, Tab **Rescue**: Datei `FM-1_015.fwsc` auswählen, dann **Install the official
   firmware**. Sie liegt im
   offiziellen Repo [m-vave/fm1_open](https://github.com/m-vave/fm1_open) unter `sdk/firmware/` (SHA-256
   `db1642b2b6fa5c2cccb11ffd13878068bb28601678d3644049f99dc40e7edb8a` – die Seite prüft genau diesen Hash; die
   Datei aus dem geklonten Repo wurde verglichen: stimmt). Alternativ die M-VAVE Workbench mit der aktuellen
   offiziellen Firmware (V16).
2. Danach die gesicherten Projekte/Presets mit der Workbench zurückspielen.
3. **Notfall** (FM-1 startet nicht mehr, kein MIDI-Port): der Masken-ROM-Modus `WL82 UBOOT1.00`
   (USB-Massenspeicher-ID `4C4A:8057`) – Vorgehen in
   [aroum/fm1-custom-fw REVERSE_ENGINEERING.md §1.3](https://github.com/aroum/fm1-custom-fw/blob/main/REVERSE_ENGINEERING.md)
   (jl-uboot-tool / MvaveFM1Unbricker; **niemals** `0x0000–0x3FFF` beschreiben, App ab `0x4000`). Für einen
   harten Brick: RP2040-Dongle („FM-1 Transporter“). Die foma-Webseite (Tab Rescue) beschreibt den Weg ebenfalls.

Hinweis: Mit der „mvave“-Plattform gibt es **keinen** OCT−-Rettungsmodus (der gehört zur Felucca-Plattform);
Rückwege sind M-VAVEs Updater, die Workbench und das Boot-ROM.
