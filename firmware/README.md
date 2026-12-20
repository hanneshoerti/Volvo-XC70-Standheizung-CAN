# Firmware: Volvo XC70 parking heater (v1.1.8)

🇬🇧 **English** · 🇩🇪 [Deutsch](README.de.md)

Lean firmware for permanent use in the car. Sketch folder: [`Volvo_XC70_Standheizung/`](Volvo_XC70_Standheizung/), web interface source: [`web/`](web/).

> ⚠️ **Status v1.1.8: in trial use on one car (XC70, 2008), no long-term test yet.** Use at your own risk, see [DISCLAIMER.md](../DISCLAIMER.md).

## Operation
| Action | Result |
|---|---|
| Light button on the key fob **2× within 3 s** | heater on or off |
| Confirmation **5× short** | start is being sent |
| Confirmation **3× long** | stop is being sent |
| Confirmation **6× very short** | start refused, battery too low (only with voltage measurement) |

Start or stop: within 3 min of its own last command, the firmware goes by that command; otherwise by status message 470. Byte 7 is a bit field and only the lower nibble is evaluated (x8 = off, x9 = starting, xA/xD = running; so 48 counts as off).
After the bus has been woken (e.g. by the key-fob button), the firmware waits until the bus has been awake for at least 2 s and the heater control unit has reported via 470 (8 s max), and only then sends the start. The start is always sent several times: a 2nd burst after 2.5 s and a 3rd after another 6 s, as long as 470 does not report "starting/running". The mirror indicators confirm immediately; the start command follows after the blinking.
When the instrument cluster is awake it sends 0B0 cyclically itself. The firmware then copies its alive counter and transmits right after a DIM frame without automatic retransmission, to avoid collisions (BUS-OFF).
After every blink sequence the indicators receive 15× 88 + 5× 08. If the ESP reboots in the middle of blinking, it sends the off sequence immediately.

## Web interface
Wi-Fi **XC70-Heizung**, default password `volvoxc70` (**please change!**), browser **http://192.168.4.1**
- Heater status (470), start/stop, last result, remaining run time, battery voltage, event list
- Settings, firmware update (upload .bin), reboot, "keep Wi-Fi on for 30 min" button
- **Bus live** (expandable): frames/s, all IDs with their latest data, and a list of changes of 0B0 (heater request,
  including the ESP's own frames), 470 (heater status), 180 (key fob), 06C (indicators) and bus awake/asleep.
  Costs practically no power while the page is closed (a few microseconds per frame while the bus is awake).

German and English: **DE/EN** switch in the top right corner (remembered in the browser, defaults to the browser language). Events and status texts come from the ESP and switch too.

<img src="../docs/images/webui-en.png" width="360" alt="Web interface (example data)">

## When is Wi-Fi on?
Wi-Fi draws about 80–120 mA, which does not suit permanent operation. Therefore (from v1.0.7):
1. **For 5 min after power-up / reboot.** If nobody connects, it switches off.
2. **As long as a device is connected to the access point** or the page is in use (every request keeps it on for 3 min); "Wi-Fi 30 min" button for longer sessions (updates).
3. **For 10 min after every heater command** (key fob or web), so you can check the event log. From v1.1.7 only in **diagnostic mode**.
4. Optionally **while the bus is active + run-on time** (setting, default 0 = off). Caution: with the heater timer set, the CEM wakes the bus every minute, so Wi-Fi would be on practically all the time.

After that the ESP can no longer be reached via Wi-Fi, not even via a home network. To change settings or update: unplug it briefly.
Without Wi-Fi the CPU runs at 80 instead of 160 MHz.

## Why light sleep instead of deep sleep?
- From **deep sleep** the ESP32 reboots (about 250–400 ms). But the light button message arrives only ~60 ms after the bus wakes up. The first press would regularly be missed.
- In **light sleep** it wakes on the first edge at CRX in ~1 ms, and everything in RAM is kept (last command, event list, run-time limit). The chip draws about 0.8 mA instead of ~0.01 mA.
- The difference is negligible because other parts draw more (see quiescent current). In addition, GPIO5 (CTX) can be held high safely in light sleep; in deep sleep this is tricky on that pin (dominant level = disturbed bus).

- **From v1.1.5:** while a heater started by the ESP is running, the ESP does **not** sleep (90 min max, or until 470 reports "off"
  or the run-time limit applies). Background: in testing the heater kept running while the ESP was awake, but switched itself off
  after a key-fob start when the ESP went to sleep. The few mA are negligible next to the heater.

## Quiescent current (estimate, please measure)
| Consumer | approx. |
|---|---|
| ESP32 in light sleep | 0.8 mA |
| SN65HVD230 normal | ~10 mA (!) |
| SN65HVD230 in standby (Rs high) | ~0.4 mA |
| Voltage regulator on the board, buck converter | 0.1–5 mA depending on type |

Without modification the transceiver is the largest consumer. At 12 V that is roughly 4–6 mA, i.e. about 100–150 mAh per day. Not critical for a few days parked, noticeable over weeks.
**Optional modification:** connect Rs (pin 8 of the SN65HVD230) to a free GPIO (e.g. GPIO16) and set `#define PIN_CAN_RS 16` in `config.h`. On the WCMCU-230, Rs is tied to GND on the board; that connection must be cut (check with a continuity tester first). According to the TI datasheet the receiver stays active in standby, so waking via CRX should still work. Please test after the modification.
A buck converter with low self-consumption (e.g. MP1584 instead of LM2596) also helps.

## Voltage measurement / low-battery protection (optional)
Everything works without it; only the protection is missing. The heater itself switches off at about 10.5 V, which is late for the battery.
Circuit from OBD pin 16 (permanent +12 V) to GPIO36 (labelled SVP / VP):
```
+12 V (OBD 16) ──[100 kΩ]──┬── GPIO36
                           ├──[22 kΩ]── GND
                           └──[100 nF]── GND
```
At 15 V the pin sees 2.7 V (measuring range up to about 3.1 V). The divider draws about 0.1 mA.
Then tick "voltage measurement is wired" in the web interface, measure at the battery with a multimeter and enter the value under "calibrate".
- **Start** only from 11.8 V (adjustable), applies to key fob and web.
- **Stop** when the heater is running and the voltage stays below 11.3 V for 60 s. The first 2 min after a start of its own (glow plug) are ignored.

## Run-time limit
Starts of its own (key fob/web) that the heater has confirmed via 470 are stopped after **40 min** (adjustable, 0 = off). Starts by the car's built-in timer are not affected. If the heater switches itself off after the start (470 goes from "running" to "off"), monitoring ends immediately and the log shows "heater switched itself off".

## Hardware notes
- **Electrolytic capacitor** 470–1000 µF (16 V) + 100 nF directly at 5 V/GND of the D1 Mini. Switching Wi-Fi on causes current peaks, otherwise brownout resets occur (shown in the web interface under "last reset").
- Wiring: CTX = GPIO5, CRX = GPIO4, CANH = OBD 3, CANL = OBD 11, R2 (120 Ω) removed. See [docs/en/hardware.md](../docs/en/hardware.md).

## Arduino IDE
Detailed guide: [docs/en/arduino-ide.md](../docs/en/arduino-ide.md).
- Board: **ESP32 Dev Module** (or "WEMOS D1 MINI ESP32"), esp32 core 3.x by Espressif
- Partition Scheme: **Minimal SPIFFS (1.9MB APP with OTA)**
- Libraries: **ESP Async WebServer** and **Async TCP**, both by **ESP32Async**. ArduinoJson is not needed.
- Copy the folder `Volvo_XC70_Standheizung` into your sketchbook folder, open `Volvo_XC70_Standheizung.ino`, upload.
- Later updates: Sketch → Export Compiled Binary → upload the `.bin` in the web interface.

## Diagnostics
- **http://<IP>/ping**: plain text page (version, uptime, reset reason, Wi-Fi signal RSSI, bus, remaining Wi-Fi time).
- If the page hangs: open /ping first (also from a phone) and report what it shows.
- Since v1.0.2: after every software reboot (OTA, reboot button) the stored RF calibration is erased and redone when Wi-Fi starts, just like after power-up.

## Long-term log (from v1.1.6)
For failures you only notice later (e.g. a cold car in the morning). Stored in flash (LittleFS on the SPIFFS partition, hence the **Minimal SPIFFS** partition scheme is required) and survives reboots and power loss.
- **log.txt / log1.txt:** every line of the event list with start number (`#12`) and time of day. The time comes from the phone once the web page has been opened; before that the time since boot is shown (`+01:23:45`).
  Plus once per hour: how often the ESP woke up, how many of those without a frame, and the share of time asleep.
  At about 28 KB, log.txt becomes log1.txt (the older file is dropped), so together they cover a few weeks.
- **rec/rNNNN.txt:** bus recording around every start/stop, every light button press (even a single one), every start abort, every command from the instrument cluster menu and every BUS-OFF: from the moment the bus wakes up until 60 s after the trigger.
  Contains: 0B0 (changes + everything the ESP sends), 470 (changes, otherwise 1×/s), 180 changes (from v1.1.7; before, every 180, which filled the buffer), 06C changes, the first frame of every other ID (shows which control units are awake) and the event lines in between.
  The last 8 recordings are kept.
- Web page → "Long-term log (flash)": view or download files, "Record now", "Delete all".
- Flash is written rarely and in small chunks (at most every 3 s, before sleeping, on reboot), never during a transmit sequence.

## Start abort and long standstill (from v1.1.6, changed in v1.1.7)
After a long standstill (about 10 h) the heater often jumped from "starting" (09) to "off" (08) after 1 s on the first start; a start a few seconds later then worked. Therefore:
- **Long standstill:** if the bus was silent for more than 3 h before waking up, the ESP waits 8 s after waking (instead of about 3 s) before sending the start burst. Log: "long standstill … waiting 8 s".
- **Start abort:** if 470 reports "off" again within 20 s of our start (and no stop came from the instrument cluster menu), the ESP restarts the heater up to 4 more times, with increasing pauses of 3, 6, 10 and 15 s. (v1.1.6: 2 times in quick succession, which was too fast.)

## Diagnostic mode (from v1.1.7)
Settings → "Diagnostic mode". **On** (default): long-term log, bus recordings, live bus view and Wi-Fi for 10 min after every heater command. **Off**: none of these. Nothing is written to flash, the bus monitor does not run, and Wi-Fi only comes on after power-up or via the button. The small event list in RAM remains.
Recommendation: leave it on until everything has worked reliably for a few weeks, then switch it off.

## Known open points
- Long-term test (quiescent current, light sleep over weeks) still pending.
- Protection against constant wake-ups: if the ESP wakes 20 times in a row without a real frame (e.g. interference on CRX, or very short bus wake-ups), it sleeps once for 15 s on the timer only and then wakes on CAN again. Up to v1.1.5 it stayed in timer mode (every 60 s) until it happened to see bus traffic, possibly all night, so a button press in the morning could be missed.

## Files
| File | Content |
|---|---|
| `Volvo_XC70_Standheizung.ino` | overview and version number only; the program is in `main.cpp` |
| `main.cpp` | setup/loop, Wi-Fi, sleep, run-time limit |
| `config.h` | pins, CAN IDs, timings, defaults |
| `can_ctrl.*` | CAN reception, light button, start/stop, indicators |
| `power.*` | voltage measurement, light sleep |
| `busmon.*` | live bus view (/api/bus) |
| `plog.*` | long-term log and bus recordings in flash (LittleFS) |
| `web.*`, `web_page.h` | web interface (async server), firmware update |
| `web/index.html`, `web/embed_html.py` | page source; after a change run `python3 web/embed_html.py` |
| `settings.*` | settings in flash |
| `evlog.*` | event list (RAM) + serial output 115200 baud |
