# Firmware: Volvo XC70 Standheizung (v1.1.8)

🇬🇧 [English](README.md) · 🇩🇪 **Deutsch**

Schlanke Firmware für den Dauerbetrieb im Auto. Sketch-Ordner: [`Volvo_XC70_Standheizung/`](Volvo_XC70_Standheizung/), Quelle der Weboberfläche: [`web/`](web/).

> ⚠️ **Stand v1.1.8: im Testbetrieb an einem Fahrzeug (XC70, 2008), noch kein Langzeittest.** Benutzung auf eigene Gefahr, siehe [HAFTUNGSAUSSCHLUSS.md](../HAFTUNGSAUSSCHLUSS.md).

## Bedienung
| Aktion | Wirkung |
|---|---|
| Lampentaste am Schlüssel **2× in 3 s** | Heizung an bzw. aus |
| Quittung **5× kurz** | Start wird gesendet |
| Quittung **3× lang** | Stopp wird gesendet |
| Quittung **6× ganz kurz** | Start abgelehnt, Batterie zu schwach (nur mit Spannungsmessung) |

Start oder Stopp: Innerhalb von 3 min nach dem eigenen letzten Befehl zählt dieser, sonst der Status 470. Byte 7 ist ein Bitfeld, ausgewertet wird das untere Nibble (x8 = aus, x9 = startet, xA/xD = läuft; 48 zählt also als aus).
Nach dem Aufwecken des Busses (z. B. durch die Schlüsseltaste) wartet die Firmware, bis der Bus mindestens 2 s wach ist
und das Heizungs-Steuergerät sich mit 470 gemeldet hat (max. 8 s), und sendet erst dann den Start. Der Start wird immer
mehrfach gesendet: 2. Paket nach 2,5 s, 3. Paket nach weiteren 6 s, solange 470 nicht „startet/läuft“ meldet. Die Quittung per Blinker kommt sofort, der Startbefehl erst nach dem Blinken.
Ist das Kombiinstrument wach, sendet es selbst zyklisch 0B0. Die Firmware übernimmt dann dessen Lebenszeichen, sendet direkt
nach einem DIM-Frame und ohne automatische Wiederholung, damit es keine Kollisionen (BUS-OFF) gibt.
Die Blinker bekommen nach jedem Blinken 15× 88 + 5× 08. Startet der ESP mitten im Blinken neu, schickt er sofort die Aus-Sequenz.

## Weboberfläche
WLAN **XC70-Heizung**, Standardpasswort `volvoxc70` (**bitte ändern!**), Browser **http://192.168.4.1**
- Heizungsstatus (470), Start/Stopp, letztes Ergebnis, Restzeit der Laufzeitgrenze, Batteriespannung, Ereignisliste
- Einstellungen, Firmware-Update (.bin hochladen), Neustart, Knopf „WLAN 30 min an lassen“
- **Bus live** (aufklappen): Frames/s, alle IDs mit letzten Daten, und eine Liste der Änderungen von 0B0 (Heizungsanforderung,
  auch die eigenen Frames des ESP), 470 (Heizungsstatus), 180 (Schlüssel), 06C (Blinker) sowie Bus wach/schläft.
  Kostet ohne geöffnete Seite praktisch keinen Strom (nur ein paar Mikrosekunden pro Frame, während der Bus wach ist).

Deutsch und Englisch: Umschalter **DE/EN** oben rechts (wird im Browser gemerkt, Standard ist die Browsersprache). Ereignisse und Statustexte kommen vom ESP und wechseln mit.

<img src="../docs/images/webui-de.png" width="360" alt="Weboberfläche (Beispieldaten)">

## Wann ist das WLAN an?
WLAN zieht ca. 80–120 mA und passt nicht zum Dauerbetrieb. Daher (ab v1.0.7):
1. **5 min nach dem Einstecken / Neustart.** Verbindet sich niemand, geht es aus.
2. **Solange ein Gerät mit dem Access Point verbunden ist** bzw. die Seite benutzt wird (jeder Aufruf hält es 3 min an),
   Knopf „WLAN 30 min“ für längere Arbeiten (Update).
3. **10 min nach jedem Heizungsbefehl** (Schlüssel oder Web), damit man im Ereignis-Log nachsehen kann. Ab v1.1.7 nur im **Diagnosemodus**.
4. Optional **bei Busaktivität + Nachlauf** (Einstellung, Standard 0 = aus). Vorsicht: Mit gesetztem Heizungs-Timer weckt
   das CEM den Bus jede Minute, das WLAN wäre dann praktisch dauernd an.

Danach ist der ESP nicht mehr per WLAN erreichbar, auch nicht übers Heim-WLAN. Zum Ändern oder Updaten: kurz ausstecken.
Ohne WLAN läuft die CPU mit 80 statt 160 MHz.

## Warum Leichtschlaf statt Tiefschlaf?
- Aus dem **Tiefschlaf** bootet der ESP32 neu (ca. 250–400 ms). Die Lampentaste kommt aber schon ~60 ms nach dem Wecken
  des Busses. Der erste Druck würde regelmäßig verpasst.
- Im **Leichtschlaf** wacht er bei der ersten Flanke an CRX in ~1 ms auf, alles im RAM bleibt erhalten (letzter Befehl,
  Ereignisliste, Laufzeitgrenze). Der Chip braucht dabei ca. 0,8 mA statt ~0,01 mA.
- Der Unterschied ist unerheblich, weil andere Bauteile mehr ziehen (siehe Ruhestrom). Außerdem kann GPIO5 (CTX) im
  Leichtschlaf sicher auf High gehalten werden; im Tiefschlaf ist das bei diesem Pin heikel (dominanter Pegel = Bus gestört).

- **Ab v1.1.5:** Solange eine selbst gestartete Heizung läuft, schläft der ESP **nicht** (höchstens 90 min bzw. bis 470 „aus“ meldet
  oder die Laufzeitgrenze greift). Hintergrund: Im Test lief die Heizung durch, wenn der ESP wach war, und ging nach einem
  Schlüsselstart mit schlafendem ESP von selbst wieder aus. Die paar mA fallen neben der Heizung nicht ins Gewicht.

## Ruhestrom (Schätzung, bitte nachmessen)
| Verbraucher | ca. |
|---|---|
| ESP32 im Leichtschlaf | 0,8 mA |
| SN65HVD230 normal | ~10 mA (!) |
| SN65HVD230 im Standby (Rs high) | ~0,4 mA |
| Spannungsregler auf dem Board, Step-Down | 0,1–5 mA je nach Typ |

Ohne Umbau ist der Transceiver der größte Verbraucher. Das sind bei 12 V grob 4–6 mA, also ca. 100–150 mAh am Tag.
Für ein paar Tage Standzeit unkritisch, über Wochen merklich.
**Optionaler Umbau:** Rs (Pin 8 des SN65HVD230) mit einem freien GPIO verbinden (z. B. GPIO16) und in `config.h`
`#define PIN_CAN_RS 16` setzen. Auf dem WCMCU-230 liegt Rs über die Platine an GND, die Verbindung muss getrennt werden
(vorher mit Durchgangsprüfer schauen). Im Standby bleibt laut TI-Datenblatt der Empfänger aktiv, das Wecken über CRX
sollte also weiter gehen. Bitte nach dem Umbau testen.
Ein Step-Down mit kleinem Eigenverbrauch (z. B. MP1584 statt LM2596) hilft auch.

## Spannungsmessung / Unterspannungsschutz (optional)
Ohne Messung läuft alles, nur der Schutz fehlt. Die Heizung selbst schaltet bei ca. 10,5 V ab, das ist für die Batterie spät.
Schaltung, OBD Pin 16 (Dauerplus) nach GPIO36 (beschriftet SVP / VP):
```
+12 V (OBD 16) ──[100 kΩ]──┬── GPIO36
                           ├──[22 kΩ]── GND
                           └──[100 nF]── GND
```
Bei 15 V liegen am Pin 2,7 V (Messbereich bis ca. 3,1 V). Der Teiler zieht ca. 0,1 mA.
Danach im Web „Spannungsmessung ist verdrahtet“ ankreuzen, mit dem Multimeter an der Batterie messen und den Wert
unter „Kalibrieren“ eintragen.
- **Start** nur ab 11,8 V (einstellbar), gilt für Schlüssel und Web.
- **Stopp**, wenn die Heizung läuft und die Spannung 60 s unter 11,3 V liegt. Die ersten 2 min nach einem eigenen Start
  (Glühstift) werden ignoriert.

## Laufzeitbegrenzung
Eigene Starts (Schlüssel/Web), die die Heizung über 470 bestätigt hat, werden nach **40 min** (einstellbar, 0 = aus) gestoppt. Starts über den Timer im Auto
bleiben unberührt. Schaltet sich die Heizung nach dem Start selbst ab (470 von „läuft“ auf „aus“), endet die Überwachung sofort und im Log steht „Heizung hat sich selbst abgeschaltet“.

## Hardware-Hinweise
- **Elko** 470–1000 µF (16 V) + 100 nF direkt an 5 V/GND des D1 Mini. Beim Einschalten des WLANs gibt es Stromspitzen,
  sonst Brownout-Neustarts (stehen im Web unter „Letzter Neustart“).
- Verkabelung wie beim Sniffer: CTX = GPIO5, CRX = GPIO4, CANH = OBD 3, CANL = OBD 11, R2 (120 Ω) ausgelötet.

## Arduino IDE
Ausführliche Anleitung: [docs/arduino-ide.md](../docs/de/arduino-ide.md).
- Board: **ESP32 Dev Module** (oder „WEMOS D1 MINI ESP32“), esp32-Core 3.x von Espressif
- Partition Scheme: **Minimal SPIFFS (1.9MB APP with OTA)**
- Bibliotheken : **ESP Async WebServer** und **Async TCP**, beide von **ESP32Async**.
  ArduinoJson wird nicht gebraucht.
- Ordner `Volvo_XC70_Standheizung` in den Sketchbook-Ordner kopieren, `Volvo_XC70_Standheizung.ino` öffnen, hochladen.
- Update später: Sketch → Kompilierte Binärdatei exportieren → `.bin` im Web hochladen.

## Diagnose
- **http://<IP>/ping**: reine Textseite (Version, Laufzeit, Neustart-Grund, WLAN-Signal RSSI, Bus, WLAN-Restzeit).
- Hängt die Seite: erst /ping aufrufen (auch vom Handy), dann melden, was kommt.
- Seit v1.0.2: Nach jedem Software-Neustart (OTA, Neustart-Knopf) wird die gespeicherte Funk-Kalibrierung gelöscht
  und beim WLAN-Start neu kalibriert, wie nach dem Einschalten.

## Langzeit-Log (ab v1.1.6)
Für Fehlschläge, die man erst später bemerkt (z. B. morgens kaltes Auto). Liegt im Flash (LittleFS auf der
SPIFFS-Partition, darum Partition Scheme **Minimal SPIFFS** nötig) und übersteht Neustart und Stromausfall.
- **log.txt / log1.txt:** jede Zeile der Ereignisliste mit Start-Nummer (`#12`) und Uhrzeit. Die Uhrzeit kommt vom
  Handy, sobald die Webseite einmal geöffnet wurde; davor steht die Zeit seit dem Start (`+01:23:45`).
  Dazu einmal pro Stunde: wie oft der ESP aufgewacht ist, davon ohne Rahmen, und der Schlafanteil.
  Bei ca. 28 KB wird log.txt zu log1.txt (ältere Datei fällt weg), zusammen also einige Wochen.
- **rec/rNNNN.txt:** Bus-Aufzeichnung rund um jeden Start/Stopp, jede Lichttaste (auch 1×), jeden Startabbruch,
  jeden Befehl aus dem Tacho-Menü und jedes BUS-OFF: ab dem Aufwachen des Busses bis 60 s nach dem Auslöser.
  Enthalten: 0B0 (Änderungen + alles, was der ESP sendet), 470 (Änderungen, sonst 1×/s), 180-Änderungen
  (ab v1.1.7, vorher jede 180 – die füllte den Puffer), 06C-Änderungen,
  der erste Rahmen jeder anderen ID (zeigt, welche Steuergeräte wach sind) und die Ereignis-Zeilen dazwischen.
  Es bleiben die letzten 8 Aufzeichnungen.
- Webseite → „Langzeit-Log (Flash)“: Dateien ansehen oder herunterladen, „Jetzt aufzeichnen“, „Alles löschen“.
- Der Flash wird selten und in kleinen Stücken beschrieben (höchstens alle 3 s, vor dem Schlafen, beim Neustart),
  nie während einer Sende-Sequenz.


## Startabbruch und lange Standzeit (ab v1.1.6, geändert in v1.1.7)
Nach langer Standzeit (ca. 10 h) sprang die Heizung beim ersten Start oft nach 1 s von „startet“ (09) auf „aus“ (08),
ein Start ein paar Sekunden später lief dann. Deshalb:
- **Lange Standzeit:** War der Bus vor dem Aufwachen länger als 3 h still, wartet der ESP nach dem Aufwachen 8 s
  (statt ca. 3 s), bevor er das Startpaket schickt. Im Log: „Lange Standzeit … warte 8 s“.
- **Startabbruch:** Meldet 470 innerhalb von 20 s nach unserem Start wieder „aus“ (und kam kein Stopp aus dem
  Tacho-Menü), startet der ESP bis zu 4× erneut, mit wachsenden Pausen von 3, 6, 10 und 15 s.
  (v1.1.6: 2×, sofort hintereinander – das war zu schnell.)


## Diagnosemodus (ab v1.1.7)
Einstellungen → „Diagnosemodus“. **An** (Standard): Langzeit-Log, Bus-Aufzeichnungen, Bus live und WLAN 10 min nach
jedem Heizungsbefehl. **Aus**: nichts davon. Es wird nichts in den Flash geschrieben, der Busmonitor läuft nicht, und
das WLAN geht nur noch nach dem Einstecken bzw. mit dem Knopf an. Die kleine Ereignisliste im RAM bleibt.
Empfehlung: an lassen, bis alles ein paar Wochen zuverlässig läuft, dann ausschalten.


## Bekannte offene Punkte
- Langzeittest (Ruhestrom, Leichtschlaf über Wochen) steht noch aus.
- Schutz gegen Dauer-Wecken: Wacht der ESP 20× hintereinander ohne echten Frame auf (z. B. Störung an CRX, oder
  sehr kurze Bus-Weckungen), schläft er einmal 15 s nur per Timer und wacht danach wieder auf CAN auf.
  Bis v1.1.5 blieb er dann so lange im Timer-Modus (alle 60 s), bis er zufällig Busverkehr sah, eventuell die
  ganze Nacht. Ein Tastendruck am Morgen konnte so verpasst werden.

## Dateien
| Datei | Inhalt |
|---|---|
| `Volvo_XC70_Standheizung.ino` | nur Überblick und Versionsnummer; das Programm steht in `main.cpp` |
| `main.cpp` | setup/loop, WLAN, Schlaf, Laufzeitgrenze |
| `config.h` | Pins, CAN-IDs, Zeiten, Standardwerte |
| `can_ctrl.*` | CAN-Empfang, Lampentaste, Start/Stopp, Blinker |
| `power.*` | Spannungsmessung, Leichtschlaf |
| `busmon.*` | Bus-Live-Ansicht (/api/bus) |
| `plog.*` | Langzeit-Log und Bus-Aufzeichnungen im Flash (LittleFS) |
| `web.*`, `web_page.h` | Weboberfläche (asynchroner Server), Firmware-Update |
| `web/index.html`, `web/embed_html.py` | Quelle der Seite; nach Änderung `python3 web/embed_html.py` |
| `settings.*` | Einstellungen im Flash |
| `evlog.*` | Ereignisliste (RAM) + serielle Ausgabe 115200 Baud |
