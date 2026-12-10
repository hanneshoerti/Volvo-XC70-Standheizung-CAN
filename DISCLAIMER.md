# Disclaimer

🇬🇧 **English** · 🇩🇪 [Deutsch](HAFTUNGSAUSSCHLUSS.md)

**Please read this completely before building the device.**

## Not an official product
This is a private hobby project. It is not affiliated with, endorsed by or reviewed by Volvo Car Corporation, Webasto, Eberspächer or any other manufacturer. Brand names are used only to describe which vehicle the project is intended for. They belong to their respective owners.

## Origin of the information
All CAN messages described here were **observed and tried out by sniffing the author's own car**. No manufacturer data, documents or software were used (e.g. no diagnostic software, no workshop manuals, no databases). All code was written from scratch.

## Use at your own risk
- Building and using this device is **entirely at your own risk and responsibility**.
- The project interferes with the **vehicle electronics**: a device on the OBD port sends messages on the vehicle's CAN bus. Incorrectly wired hardware or faulty software can cause stored fault codes, control-unit malfunctions, a flat starter battery, short circuits or damage to the vehicle.
- The messages were observed on **a single vehicle** (Volvo XC70, model year 2008, keyless entry). Whether they work the same way on other vehicles, model years, trim levels or heater types is **untested**.
- The firmware is published without any warranty (see [LICENSE](LICENSE)). To the extent permitted by law, the authors are not liable for any damage to vehicles, persons or property resulting from building or using it.

## Warranty and insurance
Modifying vehicle electronics may affect statutory warranty, manufacturer warranty or insurance claims. If in doubt, check with your workshop or insurer first. Unplug the device before taking the car to a workshop.

## Parking heater safety
- **Never** start the heater **in an enclosed space** (garage, underground car park): a fuel-operated heater produces exhaust gas containing **carbon monoxide**. Danger to life!
- **Do not operate it at filling stations** or near flammable vapours.
- **Fire hazard:** the heater's burner and exhaust pipe get very hot. Do not start it above dry grass, leaves or other flammable material. Faulty wiring (no fuse, short circuit) can also cause a cable fire.
- The heater can also be started **accidentally** via the key fob (pressing the light button twice). Consider whether this is a risk in your situation and disable the function if necessary.
- Follow the owner's manuals of the vehicle and the heater as well as local regulations.

## Electrical safety
- Pin 16 of the OBD socket is **permanent +12 V** (directly from the battery). A **fuse** (e.g. 1 A) in the supply line is strongly recommended.
- Set the buck converter to 5.0 V and measure it **before** connecting the ESP32.
- The device draws current even when the car is parked. Keep an eye on the battery's state of charge.

## Not legal advice
These notes are not legal advice. The legal situation (e.g. type approval, roadworthiness, insurance) may differ from country to country.
