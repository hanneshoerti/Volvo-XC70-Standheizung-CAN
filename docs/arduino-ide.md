# Firmware mit der Arduino IDE aufspielen

## 1. ESP32-Unterstützung installieren (einmalig)
1. **Datei → Einstellungen → Zusätzliche Boardverwalter-URLs:**
   `https://espressif.github.io/arduino-esp32/package_esp32_index.json`
2. **Werkzeuge → Board → Boardverwalter**, nach „esp32“ suchen und **esp32 von Espressif Systems** installieren (Version 3.x).

## 2. Bibliotheken
**Keine zusätzlichen Bibliotheken nötig.** Die Firmware nutzt nur, was der ESP32-Core mitbringt (CAN-Controller TWAI, WebServer, Update, Preferences).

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
1. Der ESP32 öffnet für 10 Minuten ein eigenes WLAN **XC70-Heizung** (Standardpasswort `volvo2008`). Danach ist es nur an, solange der Bus wach ist (Details in [firmware/README.md](../firmware/README.md)).
2. Mit dem Handy verbinden und im Browser **http://192.168.4.1** öffnen.
3. ⚠️ **Standardpasswörter sofort ändern!** Sie stehen öffentlich im Code. Wer im WLAN des Geräts ist, kann die Standheizung schalten.

## 6. Spätere Updates ohne USB
- **Sketch → Kompilierte Binärdatei exportieren.** Die `.bin`-Datei (im Sketch-Ordner unter `build/…`) über die Weboberfläche hochladen.
- Vorher das Auto aufschließen, damit der Bus wach ist und das WLAN an ist. Für längere Arbeiten in der Weboberfläche „WLAN 30 min an lassen“ drücken.
