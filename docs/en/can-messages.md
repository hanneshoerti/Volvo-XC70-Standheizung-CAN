# CAN messages found (Volvo XC70, 2008)

🇬🇧 **English** · 🇩🇪 [Deutsch](../de/can-botschaften.md)

All messages were observed by sniffing the author's own car.
**Tested only on one XC70, model year 2008, with keyless entry.** Other models, years and heater types are untested.

| Property | Value |
|---|---|
| Bus | MS-CAN (comfort bus, "low speed") |
| Connection | OBD pin 3 (CAN High), pin 11 (CAN Low) |
| Bit rate | 125 kbit/s |
| IDs | 11-bit (standard frames), always 8 data bytes |
| Numbering | **byte 1 to byte 8** (byte 1 = first data byte) |

![How it works](../images/how-it-works.svg)

## Overview

| ID | Byte | Meaning | Values | Direction |
|---|---|---|---|---|
| `0B0` | 3 | Parking heater start/stop | `03` start pulse, then `01`; `02` stop pulse, then `00` | ESP sends |
| `470` | 7 | Heater status | `08` off, `09` starting, `0A` / `0D` running | ESP reads |
| `180` | 2 | Light button on the key fob | `36` light on (then `12`), `24` light off (then `00`) | ESP reads |
| `06C` | 4 | Mirror indicators | `E8` on, `88` off, `08` idle | ESP sends |
| `501` | – | Network management: CEM wakes the bus | `01 01 00 00 01 …` | ESP reads |

## 0B0: start and stop the parking heater
In normal operation the car sends `0B0` about 20 times per second. Byte 3 is `00` at rest.

| Action | Frame (bytes 1–8) | Repetition |
|---|---|---|
| Start | `00 00 03 00 00 00 02 00` | 20× at 50 ms intervals |
| Stop | `00 00 02 00 00 00 02 00` | 20× at 50 ms intervals |

- When started from the instrument cluster menu, a single frame with `03` appears, after which byte 3 stays at `01`. On stop, `02` appears, then `00` again.
- A single frame was not reliable in testing, **20 repetitions every 50 ms** were.
- In the original, byte 8 toggles between `00` and `20` on every frame. This was not needed for starting.
- **Avoid collisions:** when the instrument cluster (DIM) is awake, it sends `0B0` itself. Sending the same ID with different content at the same time can put the bus into the BUS-OFF error state. The firmware therefore transmits right after a DIM frame, copies its alive counter (byte 8) and disables the CAN controller's automatic retransmission (single-shot). The same applies to `06C`.

## 470: heater status (feedback)
Byte 7: `08` = off, `09` = starting, `0A` or `0D` = running. The byte appears to be a bit field: what matters is the lower nibble (`x8` off, `x9` starting, `xA`/`xD` running). `48` has also been observed and means "off".
After a start the value changes to `09` after about 0.3 s and to `0A` after about 3 s. After a stop it may still report "running" for a while because the heater runs on to cool down.

`440` byte 3 (`10` → `1C` → `14`) and `32A` byte 3 (`38` → `39` → `3A`) also change with start/stop. The firmware does not use them.

## 180: light button (approach light)
Byte 2: briefly `36` when switching on, then `12` permanently. Briefly `24` when switching off, then `00`.
The firmware treats **two presses within 3 s** as the command to toggle the heater. A single press remains the normal approach light.

## 06C: mirror indicators (confirmation)
Byte 4 controls the indicators in the door mirrors (switched by the door modules):
`E8` (or `68`) = lit, `88` = off immediately, `08` = idle value.

Important:
- The door modules simply keep the **last** value. If you send `E8`, you must reliably send `88` and `08` afterwards, otherwise the indicators stay on. After blinking, the firmware sends 15× `88` and 5× `08`.
- The firmware copies the remaining bytes from current bus traffic and only changes byte 4. Example from a capture: `00 38 1C E8 31 B5 2F 20`.
- If the indicators ever stay on: switch the hazard lights on and off briefly, or unlock and lock the car.

Firmware patterns: **4× short** (250 ms on, 250 ms off) = start, **2× long** (1.2 s on) = stop.

## Bus asleep: waking it up
- Once parked and locked, the MS-CAN goes to sleep after a short while. The **CEM** wakes it with the network management message `501` (`01 01 00 00 01 …`). Further nodes then announce themselves (`503`, `504`, `505`, `509`, `526`, `547`). With the heater timer active, this happens about every 60 s for roughly 7 s.
- When the light button is pressed, the CEM wakes the bus itself. `180` follows only about 60 ms after `501`.
- The built-in heater timer does **not** send `0B0`. Here the heater control unit wakes the bus itself (`4FF`, then node `509`).

**Firmware wake and start sequence** (from v1.0.11):
1. If the bus is asleep, the firmware sends a first frame. The CAN controller retransmits it automatically until a control unit acknowledges it. This wakes the bus.
2. It waits until the bus has been awake for at least 2 s **and** the heater control unit has reported via `470` (8 s max).
3. Then it sends the start (20× `0B0`, every 50 ms). A second burst follows after 2.5 s and a third after another 6 s, as long as `470` does not report "starting/running".
4. When started via the key fob, the mirror indicators blink first; the start command follows afterwards.

Tested: starting with the bus asleep and the car locked works, and the car stays dark.

## Explore further
How to find such messages is described in [sniffing.md](sniffing.md). Additions for other vehicles are welcome (please state model, year and trim).
