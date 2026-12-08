#pragma once
#include <Arduino.h>

struct Settings {
  String apSsid, apPass;
  String staSsid, staPass;     // optional: Heim-WLAN / Handy-Hotspot
  bool lampTrigger;            // 2x Lampentaste schaltet die Heizung
  uint16_t maxRunMin;          // eigene Laufzeitbegrenzung (0 = aus)
  uint16_t wifiBusMin;         // WLAN bei Busaktivitaet + Nachlauf (0 = nur nach Einstecken/Wartung)
  bool vbatEnabled;            // Spannungsmessung verdrahtet?
  float vbatCal;               // Korrekturfaktor
  float vMinStart, vMinRun;
};

extern Settings settings;
void settingsLoad();
void settingsSave();
