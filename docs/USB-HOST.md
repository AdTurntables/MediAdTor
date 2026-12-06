# USB-Host: FM-1 als Zuspieler für eine USB-Soundkarte

## Aufbau

- **Bluetooth** kommt unverändert aus M-VAVEs Bibliothek `libfm1_engine.a` (A2DP-Sink, ~44 118 Hz Takt).
- **USB-Host** gibt es in der Bibliothek nicht. `platform/mvave/usbh.c` übernimmt dafür den USB0-Controller
  (Full-Speed, MUSB-artig) von der Bibliothek: Gerät-Interrupts aus, PHY in den Host-Modus, eigene Aufzählung
  (aus felucca-bsps USB-MIDI-Host). Solange der Host läuft, ruft `port.c` die USB-Audio-Funktionen der
  Bibliothek nicht mehr auf. Ist ein Computer angeschlossen, wird der Host nicht eingeschaltet.
- **Zurück** in den Geräte-Modus geht nur per Neustart (die Bibliothek kann den Controller nicht neu
  übernehmen): REC 2× auf der USB-Seite oder Aus/An.
- **Aufzählung** (Steuer-Task in `mv_loop`): Root-Port-Reset, Deskriptoren, bei Hubs deren Ports (bis zu vier
  Ebenen: große Hubs sind oft zwei Hub-Chips hintereinander, dazu z. B. der eingebaute Hub des Traktor Kontrol Z2; Hot-Plug per Abfrage aller Hub-Ports),
  erstes Gerät mit Audio-Streaming-OUT gewinnt. Eine fünfte Hub-Ebene wird nicht bedient. Die Seite zählt Hub-Chips, nicht Geräte.
- **Format-Wahl**: UAC1 und UAC2; 44,1 kHz bevorzugt, sonst 48 kHz; die Einstellung mit den meisten Kanälen
  (ab 0.2, damit alle Ausgänge wählbar sind), dann 24 vor 16 Bit. UAC1 setzt die
  Rate am Endpunkt, UAC2 an der Clock-Entity (Clock-Selector wird verfolgt). Mono-Karten bekommen L+R gemittelt,
  die übrigen Kanäle Stille. **Das Ausgangspaar ist wählbar** (1/2, 3/4 …, ALLE = auf jedem Paar), Standard 1/2;
  ein Paar, das die Karte nicht hat, spielt auf 1/2.
- **FM-1 stumm**: Solange eine Karte spielt, sind Lautsprecher und Kopfhörer des FM-1 stumm (6-ms-Blende);
  fällt die Karte weg, spielt der FM-1 wieder selbst. Ausnahme: „USB-Pegel“ = aus (dann bekommt die Karte nichts).
  „USB-Pegel“ (Einstellungen): „fest“ = ohne MASTER-Knopf, „wie Master“ = der MASTER-Knopf regelt die Karte.
- **Streaming**: Iso-OUT auf Host-EP4, ein Paket pro 1-ms-Rahmen, bedient aus dem 10-kHz-Panel-Interrupt
  (jeder zweite Takt, RAM-Code ohne Flash-Aufrufe). Asynchrone Karten liefern Feedback auf EP3 (10.14/16.16).
- **Takt**: 4-Punkt-Hermite-Resampler; ein PI-Regler hält den Ringpuffer bei 192 Frames (~4,4 ms)
  bzw. folgt dem Feedback. Ein 29-ms-Mittel entfernt das Sägezahnmuster der 128er-Audio-Blöcke.
- **Latenz** zusätzlich zur Bluetooth-Strecke: etwa 4–6 ms (Puffer + Paket) plus Puffer der Soundkarte.

## Hardware

Der FM-1 läuft auf Akku und **gibt am USB-C keine 5 V aus**. Ohne VBUS meldet sich praktisch kein USB-Gerät an.

- **USB-Hub mit eigenem Netzteil**: USB-C-Stecker/Kabel vom Hub in den FM-1, Soundkarte in den Hub.
  Achtung: manche Hubs speisen über ihren Upstream-Anschluss nicht zurück – das ist hier gewollt, der FM-1
  braucht keinen Strom vom Hub, die Soundkarte bekommt ihre 5 V vom Hub.
- **Oder ein USB-C-OTG-Adapter mit Stromeinspeisung** (OTG + PD/Lade-Eingang).
- **Geräte mit eigenem Netzteil** (z. B. Mischpulte wie Behringer Flow 8) brauchen trotzdem 5 V auf VBUS,
  um ihr USB-Interface anzumelden (die Erkennung hängt an VBUS, nicht an ihrer eigenen Stromversorgung).
  Also auch dort Hub mit Netzteil oder OTG-Adapter mit Einspeisung dazwischen.
- **Nur Full-Speed** (12 Mbit/s). Reine High-Speed-Geräte (manche UAC2-Interfaces) bieten im Full-Speed-Betrieb
  oft keine Audio-Schnittstelle an → die Seite zeigt dann „KEIN AUDIO-AUSGANG“.

## Die Seite USB-SOUNDKARTE

| Zeile | Bedeutung |
|---|---|
| Status | AUS · WARTET AUF GERAET · VERBINDE … · HUB: KEINE KARTE · SPIELT · KEIN AUDIO-AUSGANG · LOW-SPEED: NEIN · COMPUTER AM USB |
| Gerät | Produktname der Karte |
| Format | UAC1/UAC2, Rate, Bit, Kanäle |
| Takt | asynchron (+FB) / adaptiv / synchron |
| Puffer | Füllstand / Ziel in Frames (Ziel 192) |
| Nachregelung | Abweichung in ppm (typisch < ±300) |
| Pakete | gesendete Iso-Pakete (muss stetig steigen, ~1000/s) |
| Unter/Über | Puffer-Unter-/Überläufe (sollten nach dem Start stehen bleiben) |
| Feedback | Anzahl Feedback-Werte / Fehler / Variante (V0/V1) |

„Variante“: Ob der Controller Iso-Pakete im Host-Modus mit Bit 0x20 oder 0x60 in TXCSR2 sendet, ist nicht
dokumentiert. Bleibt ein Paket 20 ms hängen, schaltet die Firmware auf die andere Variante um (V1).

## Testplan am Gerät

Jeder Schritt startet erst mit „los“.

1. **Flashen** (`dist/fm1-bt-usb-0.1.fwsc`, Install-Seite). Danach Kurzcheck wie bei BT DSP: Handy koppeln,
   Musik auf dem 3,5-mm-Ausgang. USB am Computer: FM-1 als Audio-Gerät sichtbar (Geräte-Modus unverändert).
2. **Host ohne Gerät**: Computer abziehen, GLO 2× → USB-Seite, SEL. Erwartet: „WARTET AUF GERAET“,
   3,5-mm-Ausgang spielt weiter, kein Absturz nach 1 min.
3. **Soundkarte über Hub mit Netzteil** (einfache USB-Stick-Soundkarte zuerst). Erwartet: Name + Format,
   „SPIELT“, Pakete steigen, Ton aus der Karte. Notieren: Variante, ppm, Unter/Über nach 5 min.
4. **Hot-Plug**: Karte am Hub ab- und wieder anstecken; dann Hub ab/an. Erwartet: wieder „SPIELT“.
5. **Flow 8 / andere Karte** über denselben Hub.
6. **Zurück**: REC 2× → Neustart, Computer anstecken → FM-1 wieder als Audio-Gerät.

Wenn etwas schiefgeht: Aus/An bringt immer den Geräte-Modus zurück. Startet der FM-1 nicht mehr:
M-VAVE Workbench bzw. Tab *Rescue* (Originalfirmware).

## Ergebnisse am Gerät

- **0.1 (06.12.2026)**: geflasht über M-VAVE V15 (auf dem Gerät saß m-bootloader 2.4, den die Felucca-Firmware
  AdTension nicht übergeht: mit M-Flasher `download-mode`, `backup`, `firmware FM-1_015.fwsc`). Bluetooth + Display ok,
  PC erkennt USB-Audio + MIDI, Host wartet ohne Gerät, REC 2× startet neu. **Roland S-1 und Behringer UMC204HD über
  Hub: erkannt und spielen.** Traktor Kontrol Z2: nicht erkannt (eingebauter Hub = zweite Hub-Ebene, in 0.1 nicht
  bedient) → 0.2.
- **0.2 prüfen**: Z2 über Hub (zeigt die Seite „KEIN AUDIO“ mit dem Namen, bietet der Z2 bei Full-Speed keinen Ton an);
  Ausgangspaar beim UMC204HD (4 Ausgänge) und Z2 (OUT 1/2 Master, 3/4 Kopfhörer); FM-1 stumm, solange die Karte spielt;
  Lesbarkeit.
- **0.2 am Gerät**: Seite zeigte „2 Hub-Chips“ schon ohne Z2 → Andreas' Hub besteht aus zwei Hub-Chips, der Z2 wäre die
  dritte Ebene (0.2: max. 2). **0.3**: bis zu vier Ebenen.

- **0.3 am Gerät**: „3 Hub-Chips“, aber das Audio-Gerät im Z2 wird nicht eingerichtet. **0.4**: drei Versuche je Port
  mit 20/100/300 ms Erholzeit nach dem Reset, stumme Ports alle 2 s erneut (5×); die Seite zeigt „Fehler: <Schritt>“,
  Hub-Ebene, Port und VID:PID des letzten Geräts (Z2 erwartet: 17CC:1130).

## Offene Punkte (nur am Gerät klärbar)

- Host-Iso-Bits (TXCSR2, abgefangen durch die Variante), RXTYPE/Feedback-Polling im Host-Modus.
- Ob die Bibliothek nach der Übernahme noch auf den Controller zugreift (z. B. aus ihrem USB-Task).
- PHY-Host-Setup mit den Taktvorgaben der M-VAVE-Bibliothek (CLK_CON1 wird bewusst nicht geschrieben).
- Neustart über P33 (REC 2×).
- Ein Hub mit Transaction Translator ist für Full-Speed nicht nötig; Low-Speed-Geräte werden nicht bedient.

## Prüfungen am PC

- `tests/run_usbh_test.sh`: `usbh.c` gegen ein Modell von Controller, Hub und zwei Karten (UAC1 adaptiv,
  UAC2 asynchron mit Clock-Selector), 7 Szenarien, je 20 s Streaming, Sinus-Rauschabstand
  84,6 / 80,5 / 80,7 dB, keine Unterläufe.
- `tests/run.sh`: DSP wie bei BT DSP (5 495 721 Prüfungen, 0 Fehler).
- Disassembly: der Interrupt-Pfad (`mv_usbh_isr` und alles darunter) ruft nur RAM-Code auf.
