# Firmware mit der Arduino IDE aufspielen

🇬🇧 [English](../en/arduino-ide.md) · 🇩🇪 **Deutsch**

> **Ohne Kompilieren:** Fertige `.bin`-Dateien hängen an jedem [Release](https://github.com/hanneshoerti/Volvo-XC70-Standheizung-CAN/releases) (von GitHub Actions automatisch gebaut).
> - `Volvo_XC70_Standheizung.bin` für Updates über die Weboberfläche.
> - `Volvo_XC70_Standheizung-komplett-ab-0x0.bin` für das erste Flashen per USB, z. B. mit dem [ESP Web Flasher](https://espressif.github.io/esptool-js/) (Adresse `0x0`).

## 1. ESP32-Unterstützung installieren (einmalig)
1. **Datei → Einstellungen → Zusätzliche Boardverwalter-URLs:**
   `https://espressif.github.io/arduino-esp32/package_esp32_index.json`
2. **Werkzeuge → Board → Boardverwalter**, nach „esp32“ suchen und **esp32 von Espressif Systems** installieren (Version 3.x).

## 2. Bibliotheken installieren
**Werkzeuge → Bibliotheken verwalten.** Für CAN wird keine Bibliothek gebraucht, der CAN-Controller (TWAI) ist im ESP32 eingebaut.

| Suchen nach | Bibliothek | Autor |
|---|---|---|
| `ESPAsyncWebServer` | **ESP Async WebServer** | **ESP32Async** |
| `AsyncTCP` | **Async TCP** | **ESP32Async** |

Achtung: Es gibt ältere Bibliotheken mit gleichem Namen (z. B. von me-no-dev oder dvarrel). Bitte genau die von **ESP32Async** nehmen und keine zweite AsyncTCP bzw. ESPAsyncWebServer parallel installiert lassen.

## 3. Sketch öffnen
Den Ordner `firmware/Volvo_XC70_Standheizung` komplett in deinen Sketchbook-Ordner kopieren und `Volvo_XC70_Standheizung.ino` öffnen. Alle `.cpp`/`.h`-Dateien im Ordner gehören dazu und erscheinen als Tabs. Der Ordnername muss gleich heißen wie die `.ino`-Datei.

## 4. Board-Einstellungen (Menü Werkzeuge)
| Einstellung | Wert |
|---|---|
| Board | **ESP32 Dev Module** (passt für den D1 Mini; alternativ „WEMOS D1 MINI ESP32“) |
| Partition Scheme | **Minimal SPIFFS (1.9MB APP with OTA/190KB SPIFFS)**, wichtig für Updates über WLAN |
| Upload Speed | 921600 (bei Problemen 460800) |
| Port | USB-Port des D1 Mini |
| Serieller Monitor | 115200 Baud |

Dann **Hochladen**. Im Seriellen Monitor (115200 Baud) erscheinen die Ereignismeldungen. Klappt der Upload nicht: Während „Connecting…“ erscheint, die BOOT-Taste am Board gedrückt halten. Unter Windows ggf. den USB-Treiber (CP210x oder CH340, je nach Board) installieren.

## 5. Erster Start
1. Der ESP32 öffnet nach dem Einstecken für 5 Minuten ein eigenes WLAN **XC70-Heizung** (Standardpasswort `volvoxc70`). Solange ein Gerät verbunden ist, bleibt es an. Details in [firmware/README.md](../../firmware/README.de.md).
2. Mit dem Handy verbinden und im Browser **http://192.168.4.1** öffnen.
3. ⚠️ **Standardpasswörter sofort ändern!** Sie stehen öffentlich im Code. Wer im WLAN des Geräts ist, kann die Standheizung schalten.

## 6. Weboberfläche ändern (optional)
Die Seite liegt lesbar in `firmware/web/index.html` und ist gzip-komprimiert in `web_page.h` eingebettet. Nach einer Änderung `python3 embed_html.py` im Ordner `firmware/web` ausführen.

## 7. Spätere Updates ohne USB
- **Sketch → Kompilierte Binärdatei exportieren.** Die `.bin`-Datei (im Sketch-Ordner unter `build/…`) über die Weboberfläche hochladen.
- Das WLAN ist nur in den ersten 5 Minuten nach dem Einstecken an. Zum Updaten das Gerät kurz aus- und wieder einstecken. Für längere Arbeiten in der Weboberfläche „WLAN 30 min an lassen“ drücken.
