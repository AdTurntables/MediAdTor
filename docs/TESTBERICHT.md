# Testbericht

> Test report of the predecessor firmware *FM1 BT DSP* 0.1 (German, 17.11.2026), before any hardware test. Current status: [README](../README.md#status).

Stand: 17.11.2026, Version 0.1. **Auf echter FM-1-Hardware wurde nichts getestet.**

Legende: **I** = im Quellcode implementiert · **K** = erfolgreich kompiliert · **S** = in Simulation/Host-Test
geprüft · **H** = auf echter Hardware geprüft.

## 1. Durchgeführte Prüfungen

### 1.1 Build (K)

| Prüfung | Ergebnis |
|---|---|
| Firmware-Build Plattform mvave (`./build.sh`) | ok: `fm1-bt-dsp-0.1.fwsc`, Image 416 / 443 KiB, RAM 355 / 511 KiB |
| Emulator-Build (WASM) | ok, 76 KiB |
| foma-Prüfungen beim Build (keine Registerzugriffe/Inline-Asm im App-Code) | bestanden |
| `tools/check_symbols.sh`: Soft-Float / 64-Bit-Division im App-Code | keine (32-Bit-Division ist Hardware-Instruktion: kein `__divsi3` referenziert) |
| Firmware-Datei | `dist/fm1-bt-dsp-0.1.fwsc`, 467 508 Byte, SHA-256 `0ef8ebe7334fdbcc9bdb2c999f058bb340adeb1ba4daf272054404787a1202d5` |

### 1.2 Host-Tests des DSP-Kerns (S) – `tests/run.sh`, Ausgabe in [test-output.txt](test-output.txt)

5 495 721 Einzelprüfungen, **0 fehlgeschlagen**.

| Test | Ergebnis |
|---|---|
| CORDIC sin/cos über 200 000 Phasen | max. Fehler 1,56·10⁻⁸ |
| log2 (Pegel, Kurve) | max. 5,6·10⁻⁵ (0,0003 dB) |
| 64/64-Division gegen native Division | 100 000 Fälle identisch |
| Filterdesign: 5 Typen × Frequenzraster 20 Hz–20 kHz × Gain ±12 dB × 7 Q-Werte = 16 170 Designs | 0 abgelehnt; Koeffizientenfehler ≤ 2,3·10⁻⁷; Frequenzgangfehler ≤ 0,028 dB (Extremfall Tiefpass 20 Hz, Q 10) |
| EQ-Kurve des Displays gegen Referenz | ≤ 0,054 dB |
| Parameterübergabe (zwei Slots) | zweites Publish vor Abholung wird abgelehnt, Abholung im nächsten Granul |
| Bypass/neutral: bitgenau? | ja, alle Samples identisch (64 Frames verzögert), inkl. −32768 |
| Sinus-Durchlauf 25 Hz–16 kHz durch 5 aktive Bänder | Pegel-Abweichung < 0,01 dB; Rauschen + Verzerrung −129 … −133 dBFS (16-Bit-Quelle: −98 dBFS) |
| Limiter, Eingang bis +9 dB über Vollaussteuerung, Decke −0,5 dBFS | Spitze exakt an der Decke, 0 Clips |
| Profilwechsel per Überblendung (mit und ohne Headroom) | keine Klicks (2. Differenz 1,00× Ruhewert), 0,00 dB Pegelüberhöhung |
| Encoder-Schritte (Glide) | keine Klicks (0,96×), kein Überschwingen |
| Dauertest: 60 s Vollpegel-Rauschen, alle 2,9 ms zufällige Parameter (inkl. Überblendungen) | nie außerhalb 24 Bit, kein Absturz, danach Rückkehr zu bitgenauem Durchlass |

### 1.3 Browser-Emulator (S) – foma-Emulator mit simulierter Bluetooth-Quelle

Die Emulator-Plattform (`platform/web.c`) wurde um eine simulierte BT-Quelle erweitert (Status „spielt“,
Testprogramm aus Rauschen, 1 kHz + 60 Hz, Sweep). Im Chromium-Browserfenster bedient und abgelesen:

| Prüfung | Ergebnis |
|---|---|
| Start, Home-Screen mit Status `SPIELT`, Profil, Pegel | ok |
| EQ: Band wählen (SELECT), Gain (KNOB2), Q (KNOB3); Kurve und Marker folgen | ok |
| Profil-Liste, Cursor, SAVE in USER 01, Meldung „GESPEICHERT“ | ok |
| Neustart des emulierten Geräts → USER 01 belegt, geladen, EQ-Werte erhalten | ok |
| Einstellungen und Systeminfo werden angezeigt | ok |
| PLAY → Bypass: `BYP` im Kopf, Kurve grau; nochmal PLAY → zurück | ok |
| Browser-Konsole | keine Fehler |
| Gefundene und behobene Fehler | überlappende Werte im EQ-Screen, zu lange Text-/Fußzeilen, falsche Plattformanzeige im Emulator |

Grenzen: Der Emulator hat kein echtes Bluetooth, kein USB-Audio, keine echte Zeitmessung im Audio-Pfad (DSP-µs = 0)
und rechnet in WebAssembly, nicht auf dem Pi32v2.

### 1.4 Nicht getestet

Alles, was echte Hardware braucht: Bluetooth-Kopplung und -Stream, Klang am 3,5-mm-Ausgang, USB-Audio am
Computer, CPU-Last, Underruns, Flash-Schreiben auf dem Gerät, Verhalten bei Verbindungsabbruch, Akku.

## 2. Bekannte Einschränkungen

- Bluetooth-Details (Codec-Parameter, Quell-Abtastrate, RSSI, Name des Gegenübers, gekoppelte Geräte) liefert die
  SDK-API nicht → werden nicht angezeigt. Angezeigt wird das feste Ausgabeformat (SBC → 44,1 kHz 16 Bit Stereo).
- Kopplungen für Bluetooth-Audio lassen sich nicht löschen (API löscht nur BLE-Schlüssel); „BT neu starten“
  macht den FM-1 wieder sichtbar.
- Wiederverbindung macht das SDK selbst; sie ist nicht abschaltbar.
- Bluetooth-Name vermutlich „FM1 Community“ (aus der Bibliothek abgeleitet, unbestätigt).
- Automatisches Speichern nur, wenn keine Musik läuft (Flash-Schreiben = ~50 ms Stille). SAVE speichert immer sofort.
- Die Ausgaberate ist fest 44,1 kHz (Board-Takt); das SDK liefert Bluetooth bereits in dieser Rate, die Firmware resampelt nicht.

## 2a. Änderung in 0.2 (Hardware-Rückmeldung: FM-1 erscheint nicht in der Bluetooth-Liste)

- Bluetooth wird jetzt mit Audio **und** BLE-MIDI eingeschaltet. Das ist die Kombination, die M-VAVEs eigene
  Firmware immer setzt (`fm1_open/app/project.c`). MIDI wird nicht benutzt. Ob das die Ursache war, ist **nicht
  bestätigt**.
- Systeminfo, Zeile `BT Diag`: `rc` = Antwort auf das Einschalten (0 angenommen, -1 ungültig, -2 belegt, -3 nicht
  bereit), `f` = vom Stack gemeldete Funktionen (1 Audio, 2 MIDI, 3 beides), `r` = Stack bereit (1/0), `st` =
  Zustand (0 aus, 1 startet, 2 wartet, 3 verbunden, 4 spielt).
- Firmware `dist/fm1-bt-dsp-0.2.fwsc`, SHA-256 `30bb7beb4bcb64c7cf79d37d30d09e4e7448db847781a99046946988488a0372`
  (K, im Emulator angezeigt, nicht auf Hardware getestet).

## 3. Testplan für die echte FM-1-Hardware

Vorbereitung: Projekte mit der M-VAVE Workbench sichern; `FM-1_015.fwsc` (siehe Wiederherstellung) bereitlegen;
Kopfhörer **leise** einstellen (die Firmware gibt bis 0 dBFS aus).

| # | Schritt | Erwartung | Bei Abweichung notieren |
|---|---|---|---|
| H1 | Firmware flashen (Tab Install) | Gerät startet, Home-Screen `STARTET` → `WARTET` | Foto des Bildschirms; ggf. roter Absturzbildschirm mit Adresse |
| H2 | Am Handy BT-Geräte suchen | ein Eintrag erscheint, vermutlich „FM1 Community“ (Name notieren!) | Name, ob PIN verlangt wird |
| H3 | Koppeln, Musik starten | `VERBUNDEN` → `SPIELT`, IN/OUT-Pegel bewegen sich, Ton am 3,5-mm-Ausgang | Knacksen? Aussetzer? |
| H4 | PLAY (Bypass) mehrmals | Umschalten ohne Knacken; LED PLAY aus = Bypass | |
| H5 | PRESETS durch WARM/BRIGHT/BASS/VOCAL | hörbare, saubere Wechsel | |
| H6 | EQ: Band 2 Gain +12, KNOB1 langsam/schnell drehen | glatte Änderung, keine Zipper-Geräusche | |
| H7 | GLO → GLO (Systeminfo) nach 10 min Musik | `DSP/Block` deutlich < 2 902 µs, `Last` < ~70 %, Overruns ≈ 0, `BT fehl. Bl.` ≈ 0 | die Zahlen |
| H8 | Handy-Bluetooth aus, nach 20 s wieder an | Status `WARTET`, dann automatisch `VERBUNDEN` (SDK), Wiedergabe geht weiter; kein Absturz | Zeit bis zur Wiederverbindung |
| H9 | Mit dem Handy außer Reichweite gehen | Aussetzer, kein Absturz, `BT Verb/Abbr` zählt | |
| H10 | USB-C an Computer: Audio-Eingang „FM-1“ wählen, aufnehmen | bearbeitetes BT-Signal in der Aufnahme, 44,1 kHz Stereo; Ausgang analog läuft gleichzeitig | ob das Gerät als Audio-Eingang erscheint |
| H11 | Einstellungen → Quelle USB, am PC über FM-1 abspielen | Ton am 3,5-mm-Ausgang | |
| H12 | Profil in USER 01 speichern, aus- und einschalten | Profil und Einstellungen erhalten | |
| H13 | 2 h Dauerwiedergabe | stabil, Zähler unauffällig | |
| H14 | Rückweg: Original-Firmware über Rescue installieren | Original startet | |

Die Zahlen aus H7 entscheiden, ob Optimierungen (z. B. Bandanzahl, Inline-Assembler-MACs) nötig sind.
