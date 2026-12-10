# Standheizung per Funkschlüssel für den Volvo XC70 (ESP32 + CAN)

🇬🇧 [English](README.md) · 🇩🇪 **Deutsch**

Ein kleines Gerät am OBD-Anschluss startet und stoppt die werkseitige Standheizung, wenn man die **Lampentaste am Original-Funkschlüssel zweimal** drückt. Die **Spiegelblinker** bestätigen den Befehl. Keine App, kein GSM-Modul, kein Eingriff in Kabelbäume: nur ein ESP32, ein CAN-Transceiver und ein Spannungswandler.

> ⚠️ **Inoffizielles Hobbyprojekt, Benutzung auf eigene Gefahr.** Nicht mit Volvo oder einem Heizungshersteller verbunden. Das Gerät sendet Botschaften auf den CAN-Bus des Fahrzeugs. Bitte vorher [HAFTUNGSAUSSCHLUSS.md](HAFTUNGSAUSSCHLUSS.md) lesen. **Standheizung nie in geschlossenen Räumen (Kohlenmonoxid!) und nie über brennbarem Untergrund betreiben (Brandgefahr).**

![Funktionsablauf](docs/bilder/funktionsablauf.svg)

## So funktioniert es
1. Lampentaste am Schlüssel **2× innerhalb von 3 s** drücken. Das Auto (CEM) weckt den Komfort-Bus und meldet den Tastendruck.
2. Der ESP32 erkennt den Doppeldruck und quittiert sofort über die Spiegelblinker: **4× kurz = Start**, **2× lang = Stopp**.
3. Er sendet den Start- bzw. Stoppbefehl so, wie ihn sonst das Menü im Kombiinstrument schickt.
4. Ob gestartet oder gestoppt wird, entscheidet der aktuelle Heizungsstatus.

Ein einzelner Druck auf die Lampentaste bleibt ganz normal das Umfeldlicht.

Weitere Funktionen der Firmware: Laufzeitbegrenzung (Standard 40 min), Schlafmodus bei ruhendem Bus, optionaler Unterspannungsschutz, kleine Weboberfläche mit Status, Start/Stopp und Firmware-Update über WLAN.

> **Stand:** Die Botschaften und die Bedienung per Schlüssel sind am Fahrzeug erprobt. Die schlanke Firmware v1.1.2 mit Schlafmodus läuft im Testbetrieb an einem Fahrzeug, ein Langzeittest steht noch aus.

## Weboberfläche
<img src="docs/images/webui-de.png" width="360" alt="Weboberfläche (Beispieldaten)">

*Screenshot mit Beispieldaten. Umschaltbar zwischen Deutsch und Englisch (oben rechts).*

## Kompatibilität
| | |
|---|---|
| **Getestet** | Volvo XC70, Baujahr 2008, mit Keyless, werkseitige Standheizung mit Menü im Kombiinstrument |
| **Ungetestet** | alle anderen Modelle, Baujahre, Ausstattungen und Heizungstypen |

Wenn du es an einem anderen Fahrzeug ausprobierst, freuen wir uns über eine Rückmeldung (Issue) mit Modell, Baujahr und Ergebnis.

## Inhalt
| Ordner / Datei | Inhalt |
|---|---|
| [docs/de/hardware.md](docs/de/hardware.md) | **Bauplan:** Teileliste, Verdrahtungsplan, Schritt-für-Schritt-Anleitung, Erfahrungen |
| [docs/de/can-botschaften.md](docs/de/can-botschaften.md) | Alle gefundenen CAN-Botschaften mit Bedeutung |
| [docs/de/arduino-ide.md](docs/de/arduino-ide.md) | Firmware mit der Arduino IDE aufspielen |
| [docs/de/selbst-sniffen.md](docs/de/selbst-sniffen.md) | Wie man Botschaften am eigenen Auto findet |
| [firmware/](firmware/README.de.md) | Firmware für den ESP32 (Arduino-Sketch `Volvo_XC70_Standheizung`) |
| [HAFTUNGSAUSSCHLUSS.md](HAFTUNGSAUSSCHLUSS.md) | Haftung, Sicherheit, Garantie |

## Firmware herunterladen
Die Firmware wird bei jeder Änderung automatisch von GitHub Actions kompiliert. Fertige `.bin`-Dateien hängen an den [Releases](https://github.com/hanneshoerti/Volvo-XC70-Standheizung-CAN/releases). Selbst kompilieren mit der Arduino IDE: [docs/de/arduino-ide.md](docs/de/arduino-ide.md).

## Hardware in Kürze
![Verdrahtungsplan](docs/bilder/verdrahtung.svg)

- **ESP32 D1 Mini**, Versorgung 5 V an VCC
- **SN65HVD230**-Modul (WCMCU-230), **120-Ω-Widerstand R2 auslöten**
- CTX → GPIO 5, CRX → GPIO 4, 3V3, GND
- CANH → OBD **Pin 3**, CANL → OBD **Pin 11** (MS-CAN, 125 kbit/s)
- **Step-Down 12 → 5 V** an OBD **Pin 16** (Dauerplus, mit Sicherung), GND an **Pin 4/5**
- Elko **470–1000 µF** am 5-V-Ausgang, **100 µF** am ESP32

Details und Teileliste: [docs/de/hardware.md](docs/de/hardware.md).

## Sicherheit der Funkverbindung
Die Firmware öffnet ein eigenes WLAN mit Weboberfläche. **Die Standardpasswörter stehen öffentlich in diesem Repository. Bitte beim ersten Start sofort ändern!** Sonst kann jeder in WLAN-Reichweite die Heizung schalten.

## Woher stammen die Botschaften?
Ausschließlich aus eigenen Mitschnitten am eigenen Fahrzeug (siehe [docs/de/selbst-sniffen.md](docs/de/selbst-sniffen.md)). Keine Herstellerdokumente oder -software.

## Lizenz
Code und Dokumentation stehen unter der [MIT-Lizenz](LICENSE). Volvo und andere genannte Marken gehören ihren jeweiligen Inhabern und werden nur zur Beschreibung der Kompatibilität genannt.
