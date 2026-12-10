# Hardware und Bauplan

🇬🇧 [English](../en/hardware.md) · 🇩🇪 **Deutsch**

![Verdrahtungsplan](../bilder/verdrahtung.svg)

## Teileliste

| Anz. | Teil | Hinweis |
|---|---|---|
| 1 | **ESP32 D1 Mini** (ESP32-WROOM-32, „Wemos D1 Mini ESP32“) | Andere ESP32-Boards gehen vermutlich auch, dann die Pins in `config.h` anpassen (ungetestet). |
| 1 | **CAN-Transceiver SN65HVD230**, Modul **WCMCU-230** | 3,3-V-Transceiver, passt direkt zum ESP32. |
| 1 | **Step-Down-Wandler 12 V → 5 V**, mindestens 1 A | z. B. ein Modul mit MP1584 oder LM2596. Vor dem Anschließen auf 5,0 V einstellen! |
| 1 | **OBD-II-Stecker** (Stecker, nicht Buchse) mit Kabel | oder ein OBD-Verlängerungskabel, das man aufschneidet |
| 1 | **Elko 470–1000 µF**, mindestens 10 V | C1 am 5-V-Ausgang des Step-Down |
| 1 | **Elko 100 µF**, mindestens 6,3 V | C2 zwischen 3V3 und GND, nah am ESP |
| 1 | **Flachsicherung 1 A** mit fliegendem Halter | empfohlen, in der 12-V-Zuleitung |
| – | Litze, Schrumpfschlauch, kleines Gehäuse | CANH/CANL möglichst verdrillt |

## Verdrahtung

| Von | Nach |
|---|---|
| OBD **Pin 16** (+12 V Dauerplus) | Sicherung → Step-Down **IN+** |
| OBD **Pin 4** und **Pin 5** (Masse) | Step-Down **IN−** |
| Step-Down **OUT+** (5 V) | ESP32 **VCC** (5 V) |
| Step-Down **OUT−** | ESP32 **GND** |
| ESP32 **3V3** | SN65HVD230 **3V3** |
| ESP32 **GND** | SN65HVD230 **GND** |
| ESP32 **GPIO 5** | SN65HVD230 **CTX** |
| ESP32 **GPIO 4** | SN65HVD230 **CRX** |
| SN65HVD230 **CANH** | OBD **Pin 3** (MS-CAN High) |
| SN65HVD230 **CANL** | OBD **Pin 11** (MS-CAN Low) |
| C1 470–1000 µF | zwischen 5 V (+) und GND am Step-Down-Ausgang |
| C2 100 µF | zwischen 3V3 (+) und GND am ESP32 |

![OBD-Belegung](../bilder/obd-belegung.svg)

Die Pinnummern sind meist klein auf der Buchse bzw. dem Stecker eingeprägt. Vor dem ersten Einstecken mit dem Multimeter prüfen: Pin 16 gegen Pin 4 ≈ 12 V.

## Schritt für Schritt
1. **Step-Down einstellen:** Wandler an ein 12-V-Netzteil hängen und das Poti drehen, bis am Ausgang 5,0 V anliegen. Erst danach den ESP32 anschließen.
2. **R2 auf dem SN65HVD230-Modul auslöten.** Das ist der 120-Ω-Abschlusswiderstand (SMD, meist mit „121“ beschriftet). Der Bus im Auto ist schon an beiden Enden terminiert, ein dritter Widerstand stört ihn. Kontrolle mit dem Multimeter: Vorher misst man zwischen CANH und CANL am Modul etwa 120 Ω, danach deutlich mehr.
3. **Transceiver an den ESP32:** 3V3, GND, CTX → GPIO 5, CRX → GPIO 4.
4. **Elkos einlöten:** C1 am 5-V-Ausgang des Wandlers, C2 nah am ESP32 zwischen 3V3 und GND. Polarität beachten (der Streifen auf dem Elko ist Minus).
5. **Firmware aufspielen** (per USB, siehe [arduino-ide.md](arduino-ide.md)), noch **ohne** Auto.
6. **OBD-Stecker verdrahten:** Pin 16 über die Sicherung an IN+, Pin 4 und 5 an IN−, Pin 3 an CANH, Pin 11 an CANL.
7. Alles isolieren (Schrumpfschlauch), in ein Gehäuse packen, einstecken und testen.

## Optionale Erweiterungen
Beides ist in [firmware/README.md](../../firmware/README.de.md) genauer beschrieben.
- **Spannungsmessung / Unterspannungsschutz:** Spannungsteiler von OBD Pin 16 an GPIO 36 (100 kΩ nach +12 V, 22 kΩ nach GND, 100 nF nach GND). Dann startet die Heizung nur bei ausreichend geladener Batterie und wird bei Unterspannung gestoppt.
- **Weniger Ruhestrom:** Rs (Pin 8) des SN65HVD230 an einen freien GPIO (z. B. GPIO 16) legen, damit der Transceiver im Schlaf in den Standby geht. Auf dem WCMCU-230 muss dafür eine Leiterbahn getrennt werden. Ungetestet.

## Erfahrungen aus dem Bau
- **MCP2515 mit TJA1050 hat nicht zuverlässig funktioniert.** Der TJA1050 ist ein 5-V-Transceiver, der ESP32 arbeitet mit 3,3 V. Die Pegel passten nicht sauber zusammen, der Empfang war unzuverlässig. Deshalb nutzt das Projekt den **im ESP32 eingebauten CAN-Controller (TWAI)** mit dem 3,3-V-Transceiver SN65HVD230. Das braucht weniger Teile, keine SPI-Verbindung und keine Zusatzbibliothek.
- **Neustarts beim Aufwachen des Autos:** Wenn das Auto aufwacht, bricht die Spannung kurz ein. Ohne Elkos startete der ESP32 dabei gelegentlich neu (Neustart-Grund „Watchdog“). Die beiden Elkos C1 und C2 haben das behoben. Der Wandler sollte mindestens 500 mA liefern, das WLAN zieht kurze Spitzen über 300 mA.
- **Ruhestrom:** Pin 16 ist Dauerplus. Ein ESP32 mit aktivem WLAN zieht etwa 100 mA, das sind rund 2,4 Ah pro Tag. Für den Dauerbetrieb ist deshalb die stromsparende Firmware mit Schlafmodus gedacht (siehe [firmware/](../../firmware/README.de.md)). Ein Gerät ohne Schlafmodus nicht tagelang stecken lassen.
- **Nur MS-CAN anschließen.** Die Pins 6 und 14 (HS-CAN, Motor und Getriebe) werden nicht gebraucht und sollten nicht angeschlossen werden.

## Kompatibilität
Getestet **nur am Volvo XC70, Baujahr 2008, mit Keyless** und werkseitiger Standheizung (Bedienung über das Menü im Kombiinstrument). Andere Modelle der gleichen Plattform (z. B. V70, S80, XC60) verwenden vermutlich ähnliche Botschaften, das ist aber **nicht getestet**. Das gilt auch für andere Heizungstypen bzw. Hersteller.
