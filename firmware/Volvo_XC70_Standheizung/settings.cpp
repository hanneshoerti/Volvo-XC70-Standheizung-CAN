#include "settings.h"
#include "config.h"
#include <Preferences.h>

Settings settings;
static Preferences prefs;

void settingsLoad() {
  prefs.begin("xc70hz", true);
  settings.apSsid      = prefs.getString("apSsid", DEFAULT_AP_SSID);
  settings.apPass      = prefs.getString("apPass", DEFAULT_AP_PASS);
  settings.staSsid     = prefs.getString("staSsid", "");
  settings.staPass     = prefs.getString("staPass", "");
  settings.lampTrigger = prefs.getBool("lamp", true);
  settings.maxRunMin   = prefs.getUShort("maxRun", DEFAULT_MAX_RUN_MIN);
  settings.wifiBusMin  = prefs.getUShort("wifiBusM", DEFAULT_WIFI_BUS_MIN);
  settings.vbatEnabled = prefs.getBool("vbatEn", false);
  settings.vbatCal     = prefs.getFloat("vbatCal", 1.0f);
  settings.vMinStart   = prefs.getFloat("vStart", DEFAULT_VMIN_START);
  settings.vMinRun     = prefs.getFloat("vRun", DEFAULT_VMIN_RUN);
  settings.lang        = prefs.getUChar("lang", DEFAULT_LANG);
  settings.diag        = prefs.getBool("diag", DEFAULT_DIAG);
  prefs.end();
  if (settings.staSsid.isEmpty() && prefs.begin("xc70", true)) {
    // No home Wi-Fi configured yet: take it over from the CAN sniffer settings
    settings.staSsid = prefs.getString("staSsid", "");
    settings.staPass = prefs.getString("staPass", "");
    prefs.end();
  }
  if (settings.apPass.length() < 8) settings.apPass = DEFAULT_AP_PASS;
  if (!(settings.vbatCal > 0.5f && settings.vbatCal < 1.5f)) settings.vbatCal = 1.0f;
}

void settingsSave() {
  prefs.begin("xc70hz", false);
  prefs.putString("apSsid", settings.apSsid);
  prefs.putString("apPass", settings.apPass);
  prefs.putString("staSsid", settings.staSsid);
  prefs.putString("staPass", settings.staPass);
  prefs.putBool("lamp", settings.lampTrigger);
  prefs.putUShort("maxRun", settings.maxRunMin);
  prefs.putUShort("wifiBusM", settings.wifiBusMin);
  prefs.putBool("vbatEn", settings.vbatEnabled);
  prefs.putFloat("vbatCal", settings.vbatCal);
  prefs.putFloat("vStart", settings.vMinStart);
  prefs.putFloat("vRun", settings.vMinRun);
  prefs.putUChar("lang", settings.lang);
  prefs.putBool("diag", settings.diag);
  prefs.end();
}
