# Bedienung

[English](USAGE.md)

Die Bildschirme sind ab Werk englisch. **Deutsch:** GLO → erster Punkt *Language/Sprache* → SEL.

## Tasten und Regler

| Element | Funktion (überall) |
|---|---|
| **HOME** | Startseite (dort führt **SEL** durch die Schritte, siehe unten) |
| **EDIT** | Equalizer |
| **FX** | Soundprofile |
| **GLO** | Menü; nochmal GLO: USB-Details; nochmal: Systeminfo (und zurück) |
| **PLAY** | Bypass an/aus (A/B-Vergleich). LED an = DSP aktiv, LED aus = unbearbeitet |
| **REC** | Pegelspitzen, Clip- und Aussetzerzähler zurücksetzen (auf der Seite USB-Details: REC 2× = Neustart, USB zurück an den Computer) |
| **SAVE** | alles sofort speichern (im Profil-Bildschirm: aktuellen EQ in den Platz unter dem Cursor) |
| **PRESETS**-Encoder | vorheriges/nächstes Profil (leere Plätze werden übersprungen) |
| **MASTER**-Knopf | Lautstärke am 3,5-mm-Ausgang (am Anschlag exakt 0 dB) |
| LEDs der ersten 5 Tasten | welche EQ-Bänder eingeschaltet sind |

Die Fußzeile jeder Seite zeigt die Tasten, die dort etwas tun.

### Equalizer (EDIT)

| Element | Funktion |
|---|---|
| SELECT, ALGORITHM, OCT− / OCT+ | Band wählen (1 LOW … 5 HIGH) |
| KNOB1 | Frequenz (≈ 3 % je Rastung, schnelles Drehen springt weiter) |
| KNOB2 | Gain (0,5 dB je Rastung, ±12 dB) |
| KNOB3 | Güte Q (≈ 6 % je Rastung) |
| KNOB4 | Filtertyp: Peak, LowShelf, HiShelf, Hochpass, Tiefpass |
| SEL | gewähltes Band an/aus |
| die ersten 5 Tasten (von links, schwarze mitgezählt) | Band 1–5 wählen und an/aus schalten |

Jede Änderung markiert das Profil mit `*` (geändert). In einem Profil gespeichert wird erst mit SAVE im
Profil-Bildschirm; als „aktueller EQ“ bleibt sie auch so über den Neustart erhalten (siehe Auto-Speichern).

### Listen (FX, GLO)

SELECT bzw. OCT−/OCT+ bewegt den Cursor, **SEL** wählt/schaltet, **KNOB1** oder **ALGORITHM** ändert Werte.

## Bildschirme

Jede Seite hat eine Farbe im Titel: Start blau, Equalizer orange, Profile violett, USB-Details grün.

**Start (HOME):** oben der Weg des Tons als drei Stationen – **Handy** → **FM-1** → **Karte**. Eine Station ist
grün, wenn sie läuft; die Linie dazwischen wird grün, sobald Ton fließt. Darunter ein großes Feld mit dem
**nächsten Schritt** – **SEL** führt ihn aus:

| Feld | Bedeutung | SEL |
|---|---|---|
| `BLUETOOTH` verbinden (blau, „Schritt 1 von 2“) | nach dem Einschalten: der Funk ist noch aus, das Handy bleibt bei seinem anderen Gerät | startet Bluetooth |
| `BT AUS` | Bluetooth ist im Menü ausgeschaltet | schaltet es ein |
| `KOPPELN` | am Handy „MediAdTor“ wählen | startet schon einmal die USB-Karte |
| `USB-KARTE` starten (orange, „Schritt 2 von 2“) | Bluetooth steht; bis die Karte spielt, läuft der Ton am Kopfhörer-Ausgang | schaltet den USB-Host ein |
| `SUCHE ...` / `VERBINDE` (gelb) | Hub und Karte werden gesucht, mit Zahl der gefundenen Hubs | sucht neu |
| `KEIN AUDIO` / `LOW-SPEED` (rot) | Karte nicht nutzbar; die Zeile nennt VID:PID, Hub-Ebene, Port und den Schritt, der scheiterte | sucht neu (GLO 2× = Details) |
| `COMPUTER` (rot) | der USB-Anschluss hängt an einem Computer | nach dem Abziehen: startet die Karte |
| `BEREIT` (grüner Rahmen) | Karte läuft, am Handy läuft nichts | USB-Details |
| `SPIELT` (grün) | alles läuft; darüber Abtastrate und Bit, darunter Karte und Ausgang | USB-Details |

Unter dem Feld: Pegel In/Out (−48…0 dBFS; grün, gelb ab −6 dB, rot ab −1 dB), Limiter-Absenkung (GR), `CLIP`,
Lautstärke – oder ein Hilfesatz zum Schritt. Bei einer Karte mit mehr als zwei Ausgängen wählt **KNOB1** (oder
OCT−/OCT+) hier direkt das Ausgangspaar. Oben rechts steht das Profil (`*` = geändert) bzw. `Bypass`.

**Equalizer:** Frequenzgang (20 Hz–20 kHz, Raster bei 0/±6/±12 dB) mit farbigen Bandmarkern (gefüllt = an,
Rahmen = aus, weißer Rahmen = gewählt); darunter die Bänder, Frequenz, Gain, Q; der Typ steht in der Titelzeile.
Bei Bypass oder EQ aus ist die Kurve grau.

**Profile:** Flat, Warm, Bright, Bass, Vocal (Werk, nur lesen), Custom, User 01–16. `geladen` = das benutzte
Profil, `*` = seitdem geändert, `leer` = unbelegt.

**USB-Details:** Zustand, Gerätename, Format (UAC, Rate, Bit, Taktart), das Ausgangspaar als drei große Felder,
Pufferfüllung, Nachregelung in ppm, Aussetzer, gesendete Pakete, Hub-Chips, Variante und Feedback-Werte. Beim Suchen
oder nach einem Fehler: die Hub-Kette (FM → H1 → H2 …), VID:PID des Geräts und wo es stehen blieb (Hub-Ebene, Port,
Schritt). **KNOB1**/SELECT/ALGORITHM/OCT wählen das Ausgangspaar, **SEL** verbindet neu, **REC 2×** startet neu.

**System:** Firmware, Laufzeit, DSP-Last je Block (Budget 2902 µs), Spitzenzeit und die Audio-Spitze des SDK,
Bluetooth-Verbindungen/-Abbrüche und Diagnose, Aussetzer, Clips, Akku-ADC (roh, nicht kalibriert), Profilbelegung
und Speicherstatus.

## Menü (GLO)

| Punkt | Werte | Bemerkung |
|---|---|---|
| Sprache/Language | English / Deutsch | Sprache der Bildschirme (bleibt bei Werkseinstellung erhalten) |
| Bluetooth | an/aus | aus trennt die Verbindung und schaltet die Sichtbarkeit ab |
| BT beim Start | fragen / sofort | `fragen` (Vorgabe): nach dem Einschalten bleibt der Funk aus, bis man auf der Startseite **SEL** drückt; `sofort`: Bluetooth startet mit dem FM-1 |
| USB-Details | SEL | Seite der Soundkarte |
| Quelle | Bluetooth / USB / BT + USB | USB = ein Computer spielt über USB in den FM-1 |
| Limiter | aus / 0,0 / −0,5 / −1,0 / −3,0 dB | Decke des Look-ahead-Limiters |
| Auto-Headroom | an/aus | senkt den Eingang um die höchste EQ-Anhebung (kein Übersteuern) |
| Equalizer | an/aus | EQ aus, Gains und Limiter bleiben (PLAY = Bypass schaltet alles ab) |
| Eingang | −12 … +12 dB | vor dem EQ |
| Ausgang | −24 … +6 dB | nach dem EQ, vor dem Limiter |
| USB-Pegel | fest / wie Master / aus | was die Soundkarte bekommt (und ein Computer aufnimmt): `fest` vor dem MASTER-Knopf, `wie Master` danach, `aus` nichts (der FM-1 spielt dann selbst weiter) |
| Auto-Speichern | an/aus | speichert 5 s nach der letzten Änderung, aber nur wenn **keine** Musik läuft (Flash-Schreiben macht ~50 ms Stille) |
| Jetzt speichern | SEL | sofort |
| BT neu starten | SEL | Funk aus und nach 1,5 s wieder an (z. B. um ein anderes Handy zu koppeln) |
| System | SEL | Systeminfo |
| Zurück zum PC | SEL 2× | speichert und startet neu – der USB-Anschluss gehört danach wieder dem Computer |
| Werkseinstellung | SEL 2× | alles zurück, inkl. Benutzerprofile |

„SEL 2×“: das zweite SEL muss innerhalb von 4 Sekunden kommen.

## Soundprofile (Werk)

Gains sind bewusst moderat; mit Auto-Headroom bleibt die Lautheit ungefähr gleich.

| Profil | Band 1 | Band 2 | Band 3 | Band 4 | Band 5 |
|---|---|---|---|---|---|
| Flat | Low-Shelf 80 Hz 0 dB | Peak 250 Hz 0 dB | Peak 1 kHz 0 dB | Peak 3,5 kHz 0 dB | High-Shelf 10 kHz 0 dB |
| Warm | Low-Shelf 120 Hz +3 dB | Peak 300 Hz +1 dB Q 0,8 | – | Peak 3,5 kHz −1,5 dB | High-Shelf 9 kHz −2 dB |
| Bright | – | Peak 300 Hz −1 dB | – | Peak 4 kHz +2,5 dB Q 0,9 | High-Shelf 10 kHz +4 dB |
| Bass | Low-Shelf 100 Hz +6 dB | Peak 250 Hz −1,5 dB Q 1,2 | – | – | – |
| Vocal | Hochpass 100 Hz | Peak 300 Hz −2 dB | Peak 2,5 kHz +3 dB | Peak 5 kHz +1,5 dB Q 2 | High-Shelf 12 kHz −1,5 dB |

(Shelves Q 0,71, Peaks Q 1,0, wenn nicht anders angegeben.) Gespeichert werden nur Parameter: die ganze
Einstellungsdatei ist etwa 0,8 KiB groß.

## Wenn etwas nicht geht

| Anzeige | Was hilft |
|---|---|
| `SUCHE ...`, keine Karte | der Hub braucht ein eigenes Netzteil; Karte direkt an den ersten Hub stecken |
| `KEIN AUDIO` | die Karte bietet bei Full-Speed keinen Audio-Ausgang an (nur High-Speed) – per Firmware nicht lösbar |
| `LOW-SPEED` | ein Low-Speed-Gerät (Tastatur, Maus), keine Soundkarte |
| `COMPUTER` | Computer abziehen, dann SEL |
| Knacken oder Aussetzer | USB-Details: *Aussetzer* und *Takt* ablesen und mit dem Namen der Karte melden |
| der FM-1 startet nicht | M-VAVE Workbench oder Tab *Rescue* des Installers, siehe [BUILD_FLASH_RESTORE.md](BUILD_FLASH_RESTORE.md#4-restoring-the-original-firmware) |
