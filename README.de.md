# MediAdTor – schnelle Bluetooth-Brücke für den M-VAVE FM-1

[English](README.md)

<p align="center"><img src="docs/logo.png" alt="MediAdTor" width="640"></p>

> **Beta.** Diese Firmware ist noch in der Beta-Phase. Sie läuft auf echten FM-1, aber noch nicht jede Soundkarte und
> jeder Hub wurden ausprobiert, und es kann sich noch etwas ändern. Vor dem Flashen den FM-1 sichern – der Weg zurück
> zur Originalfirmware steht in [docs/BUILD_FLASH_RESTORE.md](docs/BUILD_FLASH_RESTORE.md#4-restoring-the-original-firmware).

## Download & Installation

**Aktuelle Version: 0.6 Beta** – zwei Wege auf den FM-1:

- **Im Browser (am einfachsten):** die Installer-Seite **[adturntables.github.io/MediAdTor](https://adturntables.github.io/MediAdTor/)** in
  Chrome oder Edge öffnen, den FM-1 per USB-C anschließen und **Install** drücken. Nichts herunterzuladen.
- **Als Datei:** [`mediadtor-0.6.fwsc`](https://github.com/AdTurntables/MediAdTor/releases/download/v0.6-beta/mediadtor-0.6.fwsc) aus den [Releases](https://github.com/AdTurntables/MediAdTor/releases) herunterladen und mit der
  M-VAVE Workbench wie ein offizielles Update installieren.

Vorher Projekte, Presets und Samples mit der M-VAVE Workbench sichern (siehe Schnellstart).

## Worum geht es?

Der M-VAVE FM-1 ist in letzter Zeit bekannt geworden, weil man für ihn recht einfach eigene Firmware bauen kann. Er
hat aber noch einen Vorteil, der leicht übersehen wird: **Sein Bluetooth-Ton kommt schnell an.**

Mit Bluetooth Musik zu machen oder aufzulegen war bisher schwierig – die Verzögerung zwischen Antippen und Hören war
einfach zu lang. Diese Firmware stellt die Bluetooth-Verbindung des FM-1 in den Mittelpunkt und macht ihn zum
**kabellosen Vermittler**: auf der einen Seite Handy oder Tablet, auf der anderen Musikanlage, Verstärker oder
Soundkarte.

Zum Beispiel: Mit dem Handy auf dem Sofa liegen, eine DJ-App öffnen und den Ton **ohne Kabel** an den Verstärker
schicken – der FM-1 steht beim Verstärker und hängt dort

- am **3,5-mm-Ausgang** (Line-Out) oder
- über **USB-C an einer USB-Soundkarte** (über einen Hub mit Netzteil).

Die Verzögerung ist dabei klein genug, um zu mixen und zu spielen.

## Zwei Wege zum Verstärker

**A – Line-Out:** am einfachsten, ein 3,5-mm-Kabel vom FM-1 an den Verstärker oder die Aktivboxen.

<p align="center"><img src="docs/setup-line-out.de.png" alt="Aufbau A: Handy → Bluetooth → FM-1 → 3,5-mm-Kabel → Verstärker" width="800"></p>

**B – USB-Soundkarte:** Der FM-1 steuert über einen Hub mit Netzteil eine USB-Soundkarte – für bessere Ausgänge
oder mehr Kanäle.

<p align="center"><img src="docs/setup-usb-card.de.png" alt="Aufbau B: Handy → Bluetooth → FM-1 → USB-C → Hub mit Netzteil → Soundkarte → Verstärker" width="800"></p>

## So funktioniert es

Eigene Firmware für den M-VAVE FM-1: Der FM-1 empfängt Audio vom Handy per **Bluetooth (A2DP)** und gibt es über
eine **USB-Soundkarte** an seinem USB-C-Anschluss aus – der FM-1 ist dabei der **USB-Host**. Die Karte darf an einem
USB-Hub mit Netzteil hängen, auch hinter mehreren Hubs. Solange eine Karte spielt, sind Lautsprecher und
Kopfhörer-Ausgang des FM-1 stumm. Bei Karten mit mehr als zwei Ausgängen ist das Ausgangspaar wählbar (1/2, 3/4 …
oder ALLE). Ein 5-Band-EQ und ein Look-ahead-Limiter liegen im Signalweg.

Die Bildschirme sind ab Werk **englisch**; **Deutsch** stellt man im Menü ein (GLO → *Language/Sprache*).

## Was man braucht

- Einen M-VAVE FM-1.
- Einen **USB-Hub mit eigenem Netzteil** (oder einen USB-C-OTG-Adapter mit Stromeinspeisung). Der FM-1 läuft auf
  Akku und **gibt am USB-C keine 5 V aus**; ohne 5 V meldet sich kein USB-Gerät an – auch keine Soundkarte oder
  kein Mischpult mit eigenem Netzteil.
- Eine Soundkarte nach **USB Audio Class** (UAC 1 oder UAC 2), die bei **Full-Speed** (12 Mbit/s) arbeitet.
  44,1 oder 48 kHz, 16 oder 24 Bit, beliebig viele Kanäle.

Am echten Gerät geprüft: Roland S-1 und Behringer UMC204HD, jeweils hinter einem Hub mit Netzteil.

## Schnellstart

1. Projekte, Presets und Samples der Originalfirmware mit der M-VAVE Workbench **sichern**.
2. Firmware **installieren** – auf der [Installer-Seite](https://adturntables.github.io/MediAdTor/) oder [`mediadtor-0.6.fwsc`](https://github.com/AdTurntables/MediAdTor/releases/download/v0.6-beta/mediadtor-0.6.fwsc) mit der
   M-VAVE Workbench (siehe [Download & Installation](#download--installation)).
3. FM-1 einschalten. Die Startseite zeigt den Weg des Tons als drei Stationen – **Handy → FM-1 → Karte** – und
   darunter groß den **nächsten Schritt**. **SEL** führt ihn aus:
   1. `BLUETOOTH` verbinden: SEL startet Bluetooth (vorher bleibt der Funk aus, damit der FM-1 das Handy nicht von
      einem anderen Gerät wegholt). Am Handy **MediAdTor** koppeln.
      (Kannte das Handy den FM-1 als „FM1 Community“: dort entfernen und neu koppeln.)
   2. Computer abziehen, Hub mit Netzteil und Soundkarte anstecken.
   3. `USB-KARTE` starten: SEL schaltet den USB-Host ein, die Karte wird eingerichtet, die Seite zeigt `SPIELT`.
4. Musik am Handy starten. Bei Karten mit mehreren Ausgängen wählt **KNOB1** (oder OCT−/OCT+) das Ausgangspaar
   direkt auf der Startseite.

**Zurück zum Computer:** Der USB-Anschluss gehört der Soundkarte bis zum Neustart. *Zurück zum PC* im Menü (SEL 2×),
REC 2× auf der Seite USB-Details oder Aus/An geben ihn dem Computer zurück.

Alle Tasten, Seiten und Einstellungen: [docs/BEDIENUNG.md](docs/BEDIENUNG.md).

## Grenzen

- **Nur Full-Speed.** Geräte, die ihr Audio nur bei High-Speed anbieten (manche UAC-2-Interfaces), zeigen
  `KEIN AUDIO` – das ist per Firmware nicht lösbar, der USB-Anschluss des FM-1 kann nur Full-Speed.
- Low-Speed-Geräte werden nicht bedient, höchstens vier Hub-Ebenen.
- Zurück in den Geräte-Modus (Computer) geht es nur per Neustart.
- Zusätzliche Latenz zur Bluetooth-Strecke: etwa 4–6 ms plus der Puffer der Soundkarte.

## Dank

MediAdTor baut auf [foma](https://github.com/konsumer/foma) (David Konsumer) und dem USB-Host von
[felucca-bsp](https://github.com/hugelton/felucca-bsp) (Leo Kuroshita) auf, Bluetooth kommt aus M-VAVEs SDK
([m-vave/fm1_open](https://github.com/m-vave/fm1_open)). Alle Beteiligten und Lizenzen, Datei für Datei:
[LICENSING.md](LICENSING.md). Bauen und Tests: [README.md](README.md) (englisch).
