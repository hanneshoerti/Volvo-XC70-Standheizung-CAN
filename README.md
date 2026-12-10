# Key-fob remote start for the factory parking heater – Volvo XC70 (ESP32 + CAN)

🇬🇧 **English** · 🇩🇪 [Deutsch](README.de.md)

A small device on the OBD port starts and stops the factory-fitted fuel-operated parking heater when you press the **light button on the original key fob twice**. The **mirror indicators** confirm the command. No app, no GSM module, no cutting into the wiring loom: just an ESP32, a CAN transceiver and a buck converter.

> ⚠️ **Unofficial hobby project, use at your own risk.** Not affiliated with Volvo or any heater manufacturer. The device sends messages on the vehicle's CAN bus. Please read [DISCLAIMER.md](DISCLAIMER.md) first. **Never run the heater in an enclosed space (carbon monoxide!) or above flammable ground (fire hazard).**

![How it works](docs/images/how-it-works.svg)

## How it works
1. Press the light button on the key fob **twice within 3 s**. The car (CEM) wakes the comfort bus and reports the button press.
2. The ESP32 detects the double press and immediately confirms via the mirror indicators: **4× short = start**, **2× long = stop**.
3. It sends the start or stop command just like the heater menu in the instrument cluster does.
4. Whether it starts or stops depends on the current heater status.

A single press of the light button still works as the normal approach light.

Further firmware features: run-time limit (default 40 min), sleep mode while the bus is idle, optional low-battery protection, and a small web interface with status, start/stop and firmware update over Wi-Fi.

> **Status:** The CAN messages and key-fob operation are proven on the car. The lean firmware v1.1.0 with sleep mode is in trial use on one car; a long-term test is still pending.

## Web interface
<img src="docs/images/webui-en.png" width="360" alt="Web interface (example data)">

*Screenshot with example data. Switchable between German and English (top right).*

## Compatibility
| | |
|---|---|
| **Tested** | Volvo XC70, model year 2008, keyless entry, factory parking heater controlled from the instrument cluster menu |
| **Untested** | all other models, model years, trim levels and heater types |

If you try it on another car, please report back (open an issue) with model, year and result.

## Contents
| Folder / file | Content |
|---|---|
| [docs/en/hardware.md](docs/en/hardware.md) | **Build guide:** parts list, wiring diagram, step-by-step instructions, lessons learned |
| [docs/en/can-messages.md](docs/en/can-messages.md) | All CAN messages found and what they mean |
| [docs/en/arduino-ide.md](docs/en/arduino-ide.md) | Flashing the firmware with the Arduino IDE |
| [docs/en/sniffing.md](docs/en/sniffing.md) | How to find messages on your own car |
| [firmware/](firmware/README.md) | ESP32 firmware (Arduino sketch `Volvo_XC70_Standheizung`) |
| [DISCLAIMER.md](DISCLAIMER.md) | Liability, safety, warranty |

## Download the firmware
Every change is compiled automatically by GitHub Actions. Ready-made `.bin` files are attached to the [releases](https://github.com/hanneshoerti/Volvo-XC70-Standheizung-CAN/releases). To compile it yourself with the Arduino IDE, see [docs/en/arduino-ide.md](docs/en/arduino-ide.md).

## Hardware at a glance
![Wiring diagram](docs/images/wiring.svg)

- **ESP32 D1 Mini**, powered with 5 V on VCC
- **SN65HVD230** module (WCMCU-230), **remove the 120 Ω resistor R2**
- CTX → GPIO 5, CRX → GPIO 4, 3V3, GND
- CANH → OBD **pin 3**, CANL → OBD **pin 11** (MS-CAN, 125 kbit/s)
- **Buck converter 12 → 5 V** on OBD **pin 16** (permanent +12 V, with fuse), GND on **pins 4/5**
- Electrolytic capacitor **470–1000 µF** on the 5 V output, **100 µF** at the ESP32

Details and parts list: [docs/en/hardware.md](docs/en/hardware.md).

## Wi-Fi security
The firmware opens its own Wi-Fi access point with a web interface. **The default passwords are public in this repository. Change them on first start!** Otherwise anyone within Wi-Fi range can switch the heater.

## Where do the messages come from?
Exclusively from sniffing the author's own car (see [docs/en/sniffing.md](docs/en/sniffing.md)). No manufacturer documents or software were used.

## License
Code and documentation are licensed under the [MIT License](LICENSE). Volvo and other brands mentioned belong to their respective owners and are used only to describe compatibility.
