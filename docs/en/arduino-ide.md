# Flashing the firmware with the Arduino IDE

🇬🇧 **English** · 🇩🇪 [Deutsch](../de/arduino-ide.md)

> **No compiling needed:** ready-made `.bin` files are attached to every [release](https://github.com/hanneshoerti/Volvo-XC70-Standheizung-CAN/releases) (built automatically by GitHub Actions).
> - `Volvo_XC70_Standheizung.bin` for updates via the web interface.
> - `Volvo_XC70_Standheizung-komplett-ab-0x0.bin` ("complete, from 0x0") for the first flash via USB, e.g. with the [ESP Web Flasher](https://espressif.github.io/esptool-js/) (address `0x0`).

## 1. Install ESP32 support (once)
1. **File → Preferences → Additional boards manager URLs:**
   `https://espressif.github.io/arduino-esp32/package_esp32_index.json`
2. **Tools → Board → Boards Manager**, search for "esp32" and install **esp32 by Espressif Systems** (version 3.x).

## 2. Install libraries
**Tools → Manage Libraries.** No library is needed for CAN; the CAN controller (TWAI) is built into the ESP32.

| Search for | Library | Author |
|---|---|---|
| `ESPAsyncWebServer` | **ESP Async WebServer** | **ESP32Async** |
| `AsyncTCP` | **Async TCP** | **ESP32Async** |

Caution: there are older libraries with the same name (e.g. by me-no-dev or dvarrel). Use exactly the ones by **ESP32Async** and do not keep a second AsyncTCP or ESPAsyncWebServer installed alongside.

## 3. Open the sketch
Copy the whole folder `firmware/Volvo_XC70_Standheizung` into your sketchbook folder and open `Volvo_XC70_Standheizung.ino`. All `.cpp`/`.h` files in the folder belong to it and appear as tabs. The folder name must match the `.ino` file name.

## 4. Board settings (Tools menu)
| Setting | Value |
|---|---|
| Board | **ESP32 Dev Module** (works for the D1 Mini; alternatively "WEMOS D1 MINI ESP32") |
| Partition Scheme | **Minimal SPIFFS (1.9MB APP with OTA/190KB SPIFFS)**, required for updates over Wi-Fi |
| Upload Speed | 921600 (460800 if there are problems) |
| Port | the D1 Mini's USB port |
| Serial Monitor | 115200 baud |

Then click **Upload**. The event messages appear in the Serial Monitor (115200 baud). If the upload fails: hold the BOOT button on the board while "Connecting…" is shown. On Windows you may need the USB driver (CP210x or CH340, depending on the board).

## 5. First start
1. After power-up the ESP32 opens its own Wi-Fi access point **XC70-Heizung** for 5 minutes (default password `volvoxc70`). It stays on as long as a device is connected. Details in [firmware/README.md](../../firmware/README.md).
2. Connect with your phone and open **http://192.168.4.1** in the browser.
3. ⚠️ **Change the default passwords immediately!** They are public in the code. Anyone on the device's Wi-Fi can switch the parking heater.

## 6. Changing the web interface (optional)
The page is kept readable in `firmware/web/index.html` and is embedded gzip-compressed in `web_page.h`. After a change, run `python3 embed_html.py` in the `firmware/web` folder.

## 7. Later updates without USB
- **Sketch → Export Compiled Binary.** Upload the `.bin` file (in the sketch folder under `build/…`) via the web interface.
- Wi-Fi is only on for the first 5 minutes after power-up. To update, unplug the device briefly and plug it back in. For longer sessions, press "keep Wi-Fi on for 30 min" in the web interface.
