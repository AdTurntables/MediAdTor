# Bedienung

## Tasten und Regler

| Element | Funktion (überall) |
|---|---|
| **HOME** | Hauptbildschirm |
| **EDIT** | Equalizer |
| **FX** | Soundprofile |
| **GLO** | Einstellungen; nochmal GLO: Systeminfo (und zurück) |
| **PLAY** | Bypass an/aus (A/B-Vergleich). LED an = DSP aktiv, LED aus = unbearbeitet |
| **REC** | Pegelspitzen, Clip- und Fehlerzähler zurücksetzen |
| **SAVE** | Alles sofort speichern (im Profil-Bildschirm: aktuellen EQ in den Platz unter dem Cursor) |
| **PRESETS**-Encoder | vorheriges/nächstes Profil laden (leere Plätze werden übersprungen) |
| **MASTER**-Knopf | Lautstärke am 3,5-mm-Ausgang (am Anschlag exakt 0 dB) |
| LEDs der ersten 5 Tasten | zeigen, welche EQ-Bänder eingeschaltet sind |

### Im Equalizer (EDIT)

| Element | Funktion |
|---|---|
| SELECT, ALGORITHM, OCT− / OCT+ | Band wählen (1 LOW … 5 HIGH) |
| KNOB1 | Frequenz (≈ 3 % je Rastung, schnelles Drehen springt weiter) |
| KNOB2 | Gain (0,5 dB je Rastung, ±12 dB) |
| KNOB3 | Güte Q (≈ 6 % je Rastung) |
| KNOB4 | Filtertyp: PEAK, LOW SHELF, HIGH SHELF, HIGH PASS, LOW PASS |
| SEL | gewähltes Band an/aus |
| die ersten 5 Tasten (von links, schwarze mitgezählt) | Band 1–5 wählen und an/aus schalten |

Jede Änderung am EQ markiert das Profil mit `*` (geändert). Gespeichert wird es erst mit SAVE im
Profil-Bildschirm (oder es bleibt als „aktueller EQ“ über den Neustart erhalten – siehe Auto-Speichern).

### In Listen (FX, GLO)

SELECT bzw. OCT−/OCT+ bewegt den Cursor, **SEL** wählt/schaltet, **KNOB1** oder **ALGORITHM** ändert Werte.

## Bildschirme

**Home:** Bluetooth-Zustand groß (`BT AUS`, `STARTET`, `WARTET` = bereit zum Koppeln, `VERBUNDEN`, `SPIELT`),
Hinweis zum Gerätenamen, Format (SBC, 44,1 kHz, 16 Bit, Stereo), aktives Profil, EQ/Headroom/Limiter-Status,
Pegel IN/OUT (−48…0 dBFS; grün/gelb ab −6 dB/rot ab −1 dB), Gain-Reduction des Limiters, CLIP-Anzeige, Lautstärke.

**Equalizer:** Frequenzgang-Kurve (20 Hz–20 kHz, ±15 dB, Raster bei 0/±6/±12 dB) mit farbigen Bandmarkern
(gefüllt = an, Rahmen = aus, weißer Rahmen = gewählt); darunter Band, Typ, Frequenz, Gain, Q. Bei Bypass oder
EQ aus ist die Kurve grau.

**Profile:** FLAT, WARM, BRIGHT, BASS, VOCAL (Werk, nur lesen), CUSTOM, USER 01–16. `>` = geladen,
`*` = seitdem geändert, `(leer)` = unbelegt.

**Einstellungen:**

| Punkt | Werte | Bemerkung |
|---|---|---|
| Bluetooth | AN/AUS | AUS trennt die Verbindung und schaltet die Sichtbarkeit ab |
| BT neu starten | SEL | Funk aus und nach 1,5 s wieder an (z. B. um ein anderes Handy zu koppeln) |
| Quelle | BT / USB / BT+USB | USB = Computer spielt über USB in den FM-1 |
| Eingangsgain | −12 … +12 dB | vor dem EQ |
| Ausgangsgain | −24 … +6 dB | nach dem EQ, vor dem Limiter |
| Auto-Headroom | AN/AUS | senkt den Eingang um die höchste EQ-Anhebung (verhindert Übersteuern) |
| Limiter | AUS / 0,0 / −0,5 / −1,0 / −3,0 dBFS | Decke des Look-ahead-Limiters |
| Equalizer | AN/AUS | EQ aus, Gains und Limiter bleiben aktiv (Bypass = PLAY schaltet alles ab) |
| USB-Aufnahme | FEST / NACH MASTER / AUS | was ein Computer über USB aufnimmt |
| Auto-Speichern | AN/AUS | speichert 5 s nach der letzten Änderung, aber nur wenn **nicht** gerade Musik läuft (Flash-Schreiben macht ~50 ms Stille) |
| Jetzt speichern | SEL | sofort |
| Werkseinstell. | SEL 2× | alles zurück, inkl. Benutzerprofile |
| Systeminfo | SEL | |

**Systeminfo:** Firmware, Plattform, Laufzeit, DSP-Zeit je Block (Mittel/Max in µs, Budget 2 902 µs),
längste Audio-Interrupt-Dauer in % (aus dem SDK), Blöcke/Overruns, Bluetooth-Verbindungen/-Abbrüche,
fehlende BT-Blöcke während der Wiedergabe, Clips, Akku-ADC (roh, nicht kalibriert), Profilbelegung und Speicherstatus.

## Soundprofile (Werk)

Gains sind bewusst moderat; mit Auto-Headroom bleibt die Lautheit ungefähr gleich.

| Profil | Band 1 | Band 2 | Band 3 | Band 4 | Band 5 |
|---|---|---|---|---|---|
| FLAT | Low-Shelf 80 Hz 0 dB | Peak 250 Hz 0 dB | Peak 1 kHz 0 dB | Peak 3,5 kHz 0 dB | High-Shelf 10 kHz 0 dB |
| WARM | Low-Shelf 120 Hz +3 dB | Peak 300 Hz +1 dB Q 0,8 | – | Peak 3,5 kHz −1,5 dB | High-Shelf 9 kHz −2 dB |
| BRIGHT | – | Peak 300 Hz −1 dB | – | Peak 4 kHz +2,5 dB Q 0,9 | High-Shelf 10 kHz +4 dB |
| BASS | Low-Shelf 100 Hz +6 dB | Peak 250 Hz −1,5 dB Q 1,2 | – | – | – |
| VOCAL | Hochpass 100 Hz | Peak 300 Hz −2 dB | Peak 2,5 kHz +3 dB | Peak 5 kHz +1,5 dB Q 2 | High-Shelf 12 kHz −1,5 dB |

(Shelves Q 0,71; Peaks Q 1,0 wenn nicht anders angegeben.) Gespeichert werden nur Parameter: 8 Byte je Band,
40 Byte je Profil, die ganze Einstellungsdatei ≈ 0,8 KiB (ein Flash-Sektor).
