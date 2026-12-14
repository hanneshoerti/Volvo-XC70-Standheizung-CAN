#pragma once
#include <Arduino.h>

struct Settings {
  String apSsid, apPass;
  String staSsid, staPass;     // optional: home Wi-Fi / phone hotspot
  bool lampTrigger;            // lamp button 2x toggles the heater
  uint16_t maxRunMin;          // run-time limit for our own starts (0 = off)
  uint16_t wifiBusMin;         // Wi-Fi on bus activity + after-run (0 = only after plugging in / button)
  bool vbatEnabled;            // voltage measurement wired?
  float vbatCal;               // correction factor
  float vMinStart, vMinRun;
  bool diag;                   // diagnostic mode: long-term log, bus recordings, bus live, Wi-Fi after heater commands
  uint8_t lang;                // 0 = German, 1 = English, 255 = not set
};

extern Settings settings;
void settingsLoad();
void settingsSave();

// Text in the selected language (event log, status texts). Unset -> German.
#define L(de, en) (settings.lang == 1 ? (en) : (de))
