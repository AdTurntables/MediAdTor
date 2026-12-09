# Technik: Bestandsaufnahme, Signalweg, Bluetooth, USB, Equalizer

> Background research from the predecessor firmware *FM1 BT DSP* (German, November 2026): hardware, signal path, Bluetooth, USB device mode, EQ. The USB host is described in [USB-HOST.md](USB-HOST.md).

Alle Aussagen sind mit der Quelle markiert. **[verifiziert]** heißt: im Quellcode bzw. in den Headern / der
Bibliothek nachgesehen. **[abgeleitet]** heißt: aus Symbolnamen oder Dokumentation geschlossen, nicht direkt
belegt. Nichts davon ist auf Hardware gemessen.

## 1. Untersuchte Quellen

| Quelle | Stand | Rolle |
|---|---|---|
| [aroum/fm1-custom-fw](https://github.com/aroum/fm1-custom-fw) | `7e94f7e` | Ressourcen-Hub, `REVERSE_ENGINEERING.md` (Pinout, Flash, OTA-Protokoll, Recovery). Enthält **keinen** Firmware-Quellcode. |
| [konsumer/foma](https://github.com/konsumer/foma) | `885100f` | Firmware-Framework mit zwei Plattformen (Felucca, M-VAVE-SDK), Docker-Toolchain, Browser-Emulator, Installer. **Basis dieses Projekts.** |
| [m-vave/fm1_open](https://github.com/m-vave/fm1_open) | `4c7496d` | Offizielles SDK (Header, `libfm1_engine.a`) und Original-Firmware `FM-1_015.fwsc`. foma vendort davon Stand V14 (`4d26685`); die Header sind bis auf Zeilenenden identisch **[verifiziert: diff]**. |

## 2. Hardware (AC791N / AC7911B)

| Teil | Befund | Quelle |
|---|---|---|
| SoC | JieLi AC791N (WL82), AC7911B QFN-48, Pi32v2-Kern | RE-Doku, Toolchain `-target pi32v2` |
| Rechenwerk | foma: „No FPU and no float library“; die RE-Doku nennt eine FPU. M-VAVEs `libcompiler_rt.a` enthält Soft-Float. → **Diese Firmware rechnet ausschließlich in Integer** (geprüft, dass kein Soft-Float- oder 64-Bit-Divisions-Symbol gelinkt wird: `tools/check_symbols.sh`). | foma README, Bibliothek **[verifiziert]** |
| Audio-Ausgang | ALNK0 (I²S), 24 Bit Stereo, DMA in zwei Hälften, **128 Frames je Interrupt**, Hardwarerate 44 118 Hz (nominal 44 100), externer Codec an PC0/1/2/6 | `platform/mvave/board/fm1_audio.h`, `audio.c` **[verifiziert]** |
| Analoger Eingang | keiner: „RX supplies the interrupt clock; FM1 has no connected analogue input“ | `board/fm1_audio.h` **[verifiziert]** |
| Display | 240×240 RGB565 (ST7789, SPI) | foma `fm1.h` |
| Bedienelemente | 27 Tasten, 14 Buttons, 7 Encoder, MASTER-Poti (ADC), Akku-ADC | SDK `struct fm1_controls` **[verifiziert]** |
| Flash | 1 MB intern; M-VAVE-Layout: Firmware-Platz 443 KiB, Nutzerpartition 524 KiB | foma `build.py`, `mvpack.py` |
| USB | Full-Speed-Device, Composite: USB-MIDI + USB Audio Class (Lautsprecher- und Mikrofon-Interface) | Bibliothekssymbole `uac_spk_*`, `uac_mic_*`, `uac_midi_*` **[verifiziert]** |
| Funk | 2,4 GHz, Bluetooth Classic + BLE | SDK-Header, Bibliothek |

## 3. Software-Basis: warum die Plattform „mvave“

foma hat zwei Plattformen:

- **felucca**: komplett Quellcode, eigener BLE-Stack („no JieLi library … No pairing … **and no audio**“). Kein
  Bluetooth Classic, also **kein A2DP** – für einen BT-Audioempfänger unbrauchbar.
- **mvave**: M-VAVEs Binärbibliothek mit FreeRTOS, USB, Flash, Updater und **Bluetooth Classic mit A2DP-Sink**.
  foma läuft darauf (`platform/mvave/port.c`, `sdk.c`). → **Diese Firmware nutzt „mvave“.**

Konsequenzen (aus foma übernommen): M-VAVEs Instrument steckt in der Bibliothek (wird nie gestartet, belegt aber
Flash); ~45 KiB Flash bleiben für eigenen Code (belegt jetzt: Image 416 von 443 KiB); M-VAVEs Updater bleibt
erhalten (OTA über USB-MIDI-SysEx funktioniert weiter – wichtig für Rückweg und Wiederherstellung).

## 4. Verifizierte Schnittstellen

### Bluetooth (SDK `fm1.h`, `fm1_audio_io.h`)

| API | Was sie tut | Status |
|---|---|---|
| `fm1_bluetooth_configure(FM1_BT_AUDIO \| FM1_BT_MIDI)` | Musik (Classic/A2DP) und BLE-MIDI unabhängig an/aus; nur Control-Task; 0 / -1 / -2 (busy) | **[verifiziert: Header]** |
| `fm1_bluetooth_get_status()` | `features, ready, audio_connected, audio_playing` | **[verifiziert: Header]** |
| `fm1_bluetooth_audio_read(int16_t *pcm, 128)` | nur im Audio-Interrupt; liefert 128 Frames **16-Bit-Stereo in der Board-Rate** oder 0 (inaktiv/Underrun) | **[verifiziert: Header]** |
| foma `bt_enable(BT_AUDIO)`, `bt_status()`, `bt_audio_in()` | dünne Hüllen darüber (`port.c`: `mv_bt_in` → `fm1_bluetooth_audio_read`, Q15 in int32) | **[verifiziert: Quellcode]** |

**Codec:** Das Linkerskript wird mit `@SBC_DECODER@ → sbc_decoder` erzeugt; in der Bibliothek gibt es
`sbc_decoder_*`, `a2dp_sink_media_codec`, `a2dp_1sbc_codec_private`. Ein Symbol `a2dp_2aac_sink_codec` existiert,
ein AAC-Decoder wird aber nicht gelinkt. → **SBC** **[abgeleitet: Linker/Bibliothek]**. Das SDK dekodiert und
liefert bereits PCM in der Ausgaberate; **die Firmware resampelt nicht**.

**Nicht über die API zugänglich** (deshalb nicht implementiert): ausgehandelte SBC-Parameter/Bitpool, A2DP-Abtastrate
der Quelle, RSSI/Empfangsqualität, Name des verbundenen Geräts, Liste gekoppelter Geräte, gezieltes Trennen/Verbinden
bei Classic-BT. `fm1_ble_forget_bonds()` betrifft nur BLE („Classic audio keys are retained“).

**Wiederverbindung:** Die Bibliothek enthält `reconnect_after_disconnect`, `load_reconnect_address`,
`reconnect_step`, Page-Scan-Funktionen → das SDK verbindet sich selbst neu **[abgeleitet: Symbolnamen]**.
Eine eigene Steuerung dafür bietet die API nicht.

**Gerätename:** In der Bibliothek steht die Zeichenkette `FM1 Community` direkt neben Task-Namen
(`bt_sbc_dec`, …) – sehr wahrscheinlich der Bluetooth-Name **[abgeleitet, auf Hardware zu prüfen]**. Die UI zeigt
ihn deshalb als „SDK-Name“.

### USB-Audio (SDK `fm1_audio_io.h`)

| API | Richtung | Format |
|---|---|---|
| `fm1_usb_audio_read(int32 *pcm, 128, gains_q7[2])` | Computer → FM-1 („Lautsprecher“) | Q23 + Host-Lautstärke |
| `fm1_usb_audio_write(const int32 *pcm, 128)` | FM-1 → Computer („Mikrofon“/Aufnahme) | Q23 |

USB-Audio ist **nicht** USB-MIDI: beide laufen parallel als Composite-Device (MIDI bleibt für den Updater nötig).
Der „digitale USB-Ausgang“ dieser Firmware ist das **Aufnahme-Interface**: Am Computer/Tablet erscheint der FM-1
als Audio-Eingang (44,1 kHz Stereo); dort liegt das bearbeitete Bluetooth-Signal an.
**Gleichzeitig mit dem analogen Ausgang:** ja – beide werden im selben Render-Aufruf aus demselben Block bedient
(`port.c: mv_render`) **[verifiziert: Quellcode]**, auf Hardware **nicht** getestet.
Einstellbar: `FEST` (vor dem MASTER-Knopf, konstanter Pegel – empfohlen), `NACH MASTER`, `AUS`.

### Speicher (SDK `fm1_flash_*`, foma `settings_*`)

foma speichert `[magic][länge][crc32] + Daten` am Anfang der Nutzerpartition; der Header wird zuletzt geschrieben
(ein abgebrochenes Speichern bleibt ungültig). Schreiben/Löschen schaltet das Audio ~50 ms stumm (SDK-Doku).

## 5. Signalweg

```
Audio-Interrupt alle 128 Frames (2,90 ms), board/audio.c → port.c mv_render → audio() in src/main.c
  bt_audio_in()  ──┐  (Quelle BT / USB / BT+USB)
  audio_in()     ──┴─▶ int16 × 256 → Q23 (16-Bit-Werte bleiben exakt)
                       dsp_process (src/dsp.c), in 64-Frame-Granulen:
                         Eingangsgain (inkl. Auto-Headroom) → 5 Biquads → Ausgangsgain
                         → Look-ahead-Limiter (64 Frames = 1,45 ms) → 24-Bit-Begrenzung
  port.c (hires_out): ──▶ USB-Aufnahme (FEST)            ──▶ × MASTER-Knopf ──▶ I²S → Codec → 3,5 mm
```

- **Formate:** intern Q23 in int32 (±8 388 607 = 0 dBFS) mit 8 Bit Headroom; Koeffizienten Q28; 64-Bit-Akkumulator.
- **Bit-Transparenz:** Im Bypass (oder FLAT ohne Gain/Limiter-Eingriff) ist der Ausgang **bitgenau** die
  BT-Quelle, 64 Frames später (Host-Test). Der MASTER-Knopf ist am Anschlag exakt 1,0 (Patch in `port.c`).
- **Pegel:** Die Plattform gibt jetzt **0 dBFS** aus (foma-Original: −6 dBFS, 16 Bit). M-VAVEs eigene
  Firmware nutzt für Bluetooth ebenfalls die volle Skala (`app/audio_output.c`: PCM × 254).
- **Latenz:** zusätzlich zur Bluetooth-Pufferung des SDK (unbekannt, bei A2DP/SBC typischerweise 100–200 ms)
  kommen 1,45 ms Limiter-Look-ahead und die DMA-Doppelpufferung (≈ 3–6 ms) hinzu.
  Die Latenz ist konstant (Look-ahead läuft immer, auch mit Limiter AUS).
- **Aussetzer:** Liefert das SDK während „spielt“ keinen Block, zählt die Firmware das (`BT fehl. Bl.` in
  Systeminfo) und gibt Stille aus; die Filter klingen sauber aus.

## 6. Equalizer und Dynamik

- **Filter:** RBJ-Cookbook-Biquads – Peak, Low-Shelf, High-Shelf, Hochpass, Tiefpass; je Band Typ, Frequenz
  (20 Hz–20 kHz), Gain (±12 dB in 0,5-dB-Schritten), Q (0,30–10,0; Shelves 0,30–2,00), an/aus.
- **Design in Integer:** sin/cos per CORDIC (Q30, Fehler 1,6·10⁻⁸), Gain-Faktoren aus Tabellen
  (`tools/gen_dsp_tables.py`), Normierung mit eigener 64/64-Division (keine `__divdi3`). Parameter werden vor
  dem Design begrenzt (`eq_band_sanitize`); ein Koeffizient außerhalb ±8 führt zu „Band neutral“ statt Überlauf
  (kommt im erlaubten Bereich nicht vor – Host-Test über 16 170 Kombinationen).
- **Verarbeitung:** Direktform I mit Fehlerrückführung erster Ordnung → Rest-Rauschen ≈ −130 dBFS
  (Host-Test, gegen Double-Precision-Referenz). Neutrale Bänder werden übersprungen (CPU).
- **Klickfrei:** kleine Änderungen (Encoder) **gleiten** – Koeffizienten und Gains je Granul 1/8 zum Ziel
  (≈ 12 ms Zeitkonstante). Da die stabilen (a1, a2) ein konvexes Dreieck bilden, bleibt jeder Zwischenschritt
  stabil. Große Änderungen (Profil laden, Bypass, Band an/aus, Filtertyp, EQ an/aus) werden **überblendet**:
  alte und neue Kette laufen 23 ms parallel, linear gemischt – kein Pegelsprung (Host-Test: 0,00 dB Überschwinger).
- **Schutz vor Übersteuerung:** Auto-Headroom senkt den Eingang um die höchste Anhebung der EQ-Kurve;
  Limiter mit 1,45 ms Look-ahead hält die Decke (0 / −0,5 / −1 / −3 dBFS) ohne Überschreitung (Host-Test mit +9 dB
  über Vollaussteuerung); danach harte 24-Bit-Begrenzung mit Clip-Zähler.
- **Kurve auf dem Display:** exakter Betragsfrequenzgang aller Bänder an 120 log-verteilten Frequenzen
  (Fehler < 0,06 dB gegenüber Referenz), numerisch stabil über die sin²(ω/2)-Form.

## 7. Änderungen an der foma-Plattform (alle mit Grund)

| Datei | Änderung | Grund |
|---|---|---|
| `tools/build.py` | Option `hires_out` (Standard aus) | 24-Bit-Ausgabe statt 16 Bit/−6 dBFS |
| `platform/fm1.h` | `FOMA_HIRES_OUT`, `audio_stats()`, `battery_raw()`, `usb_out_mode()` | Diagnose, Akku-ADC, USB-Modus |
| `platform/mvave/port.c` | Hires-Pfad: Q23, MASTER am Anschlag exakt 1,0, USB-Aufnahme vor/nach MASTER/aus; −8 388 608 zulässig | Bit-Transparenz, USB-Ausgang |
| `platform/mvave/sdk.c`, `bridge.h` | `fm1_audio_stats_read` und Akku-ADC durchgereicht | Underrun-/Lastanzeige |
| `platform/web.c` | simulierte BT-Quelle (Rauschen, Töne, Sweep), Hires-Skalierung, Stubs | Test im Emulator |

Original-SDK, Bootloader, Updater und Flash-Layout sind **unverändert**.

## 8. Nebenläufigkeit und Ressourcen

- Audio-Interrupt (`audio()`) und Control-Task (`loop()`) teilen nur: die DSP-Parameterübergabe
  (zwei Slots, `pub`/`ack`-Zähler – der Control-Task schreibt nur den Slot, den der Interrupt nicht liest, und erst
  nachdem der letzte Satz abgeholt ist) und `volatile`-Zähler mit je einem Schreiber (Meter-Rücksetzen kann
  höchstens den Spitzenwert eines Granuls verlieren).
- Keine Speicherallokation, kein Flash-Zugriff, kein Bildschirm im Audio-Pfad.
- Flash: Image 416 / 443 KiB. RAM: 355 / 511 KiB (Rest SDK-Heap). DSP-Zustand ≈ 2 KiB.
- CPU: unbekannt bis zum Hardware-Test. Systeminfo zeigt die gemessene DSP-Zeit je Block (µs; Budget 2 902 µs)
  und die längste Audio-Interrupt-Dauer in % des Blocks (aus `fm1_audio_stats_read`).
- Display: Pegel ~12 Hz, nur geänderte Zeilen; EQ-Grafik höchstens ~16 Hz.
