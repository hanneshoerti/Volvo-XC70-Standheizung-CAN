# Sniffing: finding messages on your own car

🇬🇧 **English** · 🇩🇪 [Deutsch](../de/selbst-sniffen.md)

If your car behaves differently or you are looking for other functions, you can capture the messages yourself. The hardware from [hardware.md](hardware.md) is suitable as is.

## Ground rules
- While capturing, **only listen** (listen-only mode of the CAN controller). The ESP32 then neither transmits nor acknowledges anything, and the bus is not affected.
- Only transmit once you know exactly what a message does. Always transmit deliberately and briefly.
- Captures (`.log`, `.csv`) contain data from your car. Check what is in them before sharing. Vehicle identification numbers are rare on the comfort bus, but possible.

## Tools
- **ESP32 in listen-only mode** with firmware that forwards frames via serial or Wi-Fi, e.g. in **GVRET** format.
- **[SavvyCAN](https://www.savvycan.com/)** (free) for viewing, filtering and comparing. It can read GVRET devices directly and open `candump` logs or CSV.
- Alternatively on Linux: `can-utils` (`candump`, `cansniffer`) with a SocketCAN adapter.

## Method: baseline and markers
1. **Record a baseline:** capture for 30–60 s while doing everything *except* the action you are looking for (e.g. scroll through the menu to the parking heater, but don't start it).
2. **Trigger the action** and note the time or set a marker.
3. **Compare:** look for IDs or byte values that never appeared in the baseline and show up shortly after the marker.
4. **Repeat:** action and counter-action (start, stop, start) several times. The right message appears every time.
5. **Separate cause and effect:** the request comes first; status messages from other control units follow a few hundred ms later. For the parking heater, `0B0` was the request and `470`, `440`, `32A` were status messages.
6. **Transmit test:** only then send the request yourself, ideally with the ignition on (bus awake), and watch the status message.

## Typical pitfalls
- **Bus asleep:** no frames arrive when the car is parked. Opening a door or switching the ignition on wakes it.
- **Once is often not enough:** many messages are sent cyclically. A single frame of your own gets lost; several repetitions at the original message's rate help.
- **States get stuck:** some receivers simply keep the last value (see mirror indicators `06C`). Always send the idle value after a test.
- **Termination resistor:** the 120 Ω resistor on the transceiver module must be removed for use in the car.
