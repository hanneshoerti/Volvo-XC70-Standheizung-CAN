# Hardware and build guide

🇬🇧 **English** · 🇩🇪 [Deutsch](../de/hardware.md)

![Wiring diagram](../images/wiring.svg)

## Parts list

| Qty | Part | Notes |
|---|---|---|
| 1 | **ESP32 D1 Mini** (ESP32-WROOM-32, "Wemos D1 Mini ESP32") | Other ESP32 boards will probably work too; adjust the pins in `config.h` (untested). |
| 1 | **CAN transceiver SN65HVD230**, module **WCMCU-230** | 3.3 V transceiver, connects directly to the ESP32. |
| 1 | **Buck converter 12 V → 5 V**, at least 1 A | e.g. a module with MP1584 or LM2596. Set it to 5.0 V before connecting! |
| 1 | **OBD-II plug** (male, not the socket) with cable | or an OBD extension cable cut open |
| 1 | **Electrolytic capacitor 470–1000 µF**, at least 10 V | C1 on the buck converter's 5 V output |
| 1 | **Electrolytic capacitor 100 µF**, at least 6.3 V | C2 between 3V3 and GND, close to the ESP |
| 1 | **Blade fuse 1 A** with inline holder | recommended, in the 12 V supply line |
| – | Stranded wire, heat-shrink tubing, small enclosure | twist CANH/CANL if possible |

## Wiring

| From | To |
|---|---|
| OBD **pin 16** (+12 V permanent) | fuse → buck converter **IN+** |
| OBD **pin 4** and **pin 5** (ground) | buck converter **IN−** |
| Buck converter **OUT+** (5 V) | ESP32 **VCC** (5 V) |
| Buck converter **OUT−** | ESP32 **GND** |
| ESP32 **3V3** | SN65HVD230 **3V3** |
| ESP32 **GND** | SN65HVD230 **GND** |
| ESP32 **GPIO 5** | SN65HVD230 **CTX** |
| ESP32 **GPIO 4** | SN65HVD230 **CRX** |
| SN65HVD230 **CANH** | OBD **pin 3** (MS-CAN High) |
| SN65HVD230 **CANL** | OBD **pin 11** (MS-CAN Low) |
| C1 470–1000 µF | between 5 V (+) and GND at the buck converter output |
| C2 100 µF | between 3V3 (+) and GND at the ESP32 |

![OBD pinout](../images/obd-pinout.svg)

The pin numbers are usually embossed in small print on the socket or plug. Before plugging in for the first time, check with a multimeter: pin 16 to pin 4 ≈ 12 V.

## Step by step
1. **Set the buck converter:** connect it to a 12 V supply and turn the trimmer until the output reads 5.0 V. Only then connect the ESP32.
2. **Remove R2 from the SN65HVD230 module.** This is the 120 Ω termination resistor (SMD, usually marked "121"). The car's bus is already terminated at both ends; a third resistor disturbs it. Check with a multimeter: before, you measure about 120 Ω between CANH and CANL on the module, afterwards much more.
3. **Connect the transceiver to the ESP32:** 3V3, GND, CTX → GPIO 5, CRX → GPIO 4.
4. **Solder in the capacitors:** C1 on the converter's 5 V output, C2 close to the ESP32 between 3V3 and GND. Mind the polarity (the stripe on the capacitor marks minus).
5. **Flash the firmware** (via USB, see [arduino-ide.md](arduino-ide.md)), still **without** the car.
6. **Wire the OBD plug:** pin 16 via the fuse to IN+, pins 4 and 5 to IN−, pin 3 to CANH, pin 11 to CANL.
7. Insulate everything (heat-shrink), put it in an enclosure, plug it in and test.

## Optional extensions
Both are described in more detail in [firmware/README.md](../../firmware/README.md).
- **Voltage measurement / low-battery protection:** voltage divider from OBD pin 16 to GPIO 36 (100 kΩ to +12 V, 22 kΩ to GND, 100 nF to GND). The heater then only starts with a sufficiently charged battery and is stopped on low voltage.
- **Lower quiescent current:** connect Rs (pin 8) of the SN65HVD230 to a free GPIO (e.g. GPIO 16) so the transceiver goes into standby during sleep. On the WCMCU-230 a trace has to be cut for this. Untested.

## Lessons learned
- **MCP2515 with TJA1050 did not work reliably.** The TJA1050 is a 5 V transceiver while the ESP32 runs at 3.3 V. The logic levels did not match cleanly and reception was unreliable. That is why the project uses the **ESP32's built-in CAN controller (TWAI)** with the 3.3 V SN65HVD230 transceiver. Fewer parts, no SPI wiring and no extra library.
- **Resets when the car wakes up:** when the car wakes up, the voltage dips briefly. Without capacitors the ESP32 occasionally rebooted (reset reason "watchdog"). The two capacitors C1 and C2 fixed this. The converter should deliver at least 500 mA; Wi-Fi draws short peaks above 300 mA.
- **Quiescent current:** pin 16 is permanent +12 V. An ESP32 with Wi-Fi on draws about 100 mA, roughly 2.4 Ah per day. That is why the low-power firmware with sleep mode is intended for permanent use (see [firmware/](../../firmware/README.md)). Do not leave a device without sleep mode plugged in for days.
- **Connect MS-CAN only.** Pins 6 and 14 (HS-CAN, engine and gearbox) are not needed and should not be connected.

## Compatibility
Tested **only on a Volvo XC70, model year 2008, with keyless entry** and a factory parking heater (controlled from the instrument cluster menu). Other models on the same platform (e.g. V70, S80, XC60) probably use similar messages, but this is **untested**. The same applies to other heater types or manufacturers.
