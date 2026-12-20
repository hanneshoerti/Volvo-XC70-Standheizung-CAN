// ============================================================
//  Volvo XC70 parking heater (Standheizung)  -  Firmware version 1.1.8
//  (the version number lives in config.h: FW_VERSION; it is printed on the
//   serial port at start-up and shown at the top of the web page)
// ============================================================
// Volvo XC70 2008, MS-CAN 125 kbit/s
// ESP32 D1 Mini + SN65HVD230 on OBD pins 3/11, permanent +12 V from pin 16 via a step-down converter.
//
// - Lamp button on the key fob 2x within 3 s: heater on/off, acknowledged by the mirror indicators
//   (5x short = start, 3x long = stop, 6x very short = refused, battery too low)
// - Light sleep while the bus is asleep; any dominant bit on CRX wakes it within approx. 1 ms
// - Wi-Fi only for 5 min after plugging in / reboot. Stays on while a device is connected
//   or the page is in use; then off until the next plug-in.
//   On the page, the button "keep Wi-Fi on for 30 min" extends it (e.g. for an update).
//   Also 10 min after every heater command (key/web), to check the event log (diagnostic mode only).
//   Optional (setting, default off): Wi-Fi also on bus activity + after-run.
// - CPU 80 MHz without Wi-Fi, 160 MHz with Wi-Fi
// - Run-time limit for our own confirmed starts; undervoltage protection (optional, ADC on GPIO36)
// - Web UI in German and English (switch at the top of the page)
//
// The program itself is in main.cpp (setup/loop) and the other .cpp files of this folder.
