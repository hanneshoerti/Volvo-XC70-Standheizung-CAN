// ============================================================
//  Volvo XC70 parking heater (Standheizung)  -  Firmware version 1.1.7
//  (the version number lives in config.h: FW_VERSION; it is printed on the
//   serial port at start-up and shown at the top of the web page)
// ============================================================
// Volvo XC70 2008, MS-CAN 125 kbit/s
// ESP32 D1 Mini + SN65HVD230 on OBD pins 3/11, permanent +12 V from pin 16 via a step-down converter.
//
// - Lamp button on the key fob 2x within 3 s: heater on/off, acknowledged by the mirror indicators
//   (4x short = start, 2x long = stop, 6x very short = refused, battery too low)
// - Light sleep while the bus is asleep; any dominant bit on CRX wakes it within approx. 1 ms
// - Wi-Fi only for 5 min after plugging in / reboot. Stays on while a device is connected
//   or the page is in use; then off until the next plug-in.
//   On the page, the button "keep Wi-Fi on for 30 min" extends it (e.g. for an update).
//   Also 10 min after every heater command (key/web), to check the event log (diagnostic mode only).
//   Optional (setting, default off): Wi-Fi also on bus activity + after-run.
// - CPU 80 MHz without Wi-Fi, 160 MHz with Wi-Fi
// - Run-time limit for our own confirmed starts; undervoltage protection (optional, ADC on GPIO36)
// - Web UI in German and English (switch at the top of the page)
#include <Arduino.h>
#include <WiFi.h>
#include <esp_system.h>
#include <esp_phy_init.h>
#include <esp_wifi.h>
#include "config.h"
#include "settings.h"
#include "evlog.h"
#include "can_ctrl.h"
#include "power.h"
#include "web.h"
#include "plog.h"

static bool wifiOn = false, wifiWanted = false;
static uint32_t wifiUntil = 0;
static uint32_t awakeSinceMs = 0, rxAtWake = 0, noFrameWakes = 0;
static uint32_t sleepCount = 0;
// statistics for the long-term log (one line per hour)
static uint32_t hrWakes = 0, hrNoFrame = 0, hrTimer = 0, hrSince = 0;
static uint64_t sleepTotalMs = 0;
static uint32_t uvSinceMs = 0, uvLastStopMs = 0;
static bool uvStopped = false;
static esp_reset_reason_t resetRr = ESP_RST_POWERON;

// ---------- Wi-Fi ----------
static void wifiKeep(uint32_t ms) {
  uint32_t t = millis() + ms;
  if (!wifiWanted || (int32_t)(t - wifiUntil) > 0) wifiUntil = t;
  wifiWanted = true;
}

uint32_t appWifiLeftS() {
  if (!wifiWanted) return 0;
  int32_t left = (int32_t)(wifiUntil - millis());
  return left > 0 ? (uint32_t)left / 1000 : 0;
}
uint32_t appSleepCount() { return sleepCount; }
uint8_t appSleepPercent() { return millis() ? (uint8_t)(sleepTotalMs * 100 / millis()) : 0; }
const char *appResetReason() {
  esp_reset_reason_t rr = resetRr;
  return rr == ESP_RST_POWERON ? L("Einschalten", "power-on") : rr == ESP_RST_BROWNOUT ? L("BROWNOUT (Spannungseinbruch!)", "BROWNOUT (voltage dip!)") :
         rr == ESP_RST_PANIC ? L("Absturz", "crash") : (rr == ESP_RST_INT_WDT || rr == ESP_RST_TASK_WDT || rr == ESP_RST_WDT) ? "Watchdog" :
         rr == ESP_RST_SW ? L("Software-Neustart", "software reboot") : rr == ESP_RST_EXT ? L("Reset-Taste", "reset button") : L("sonstiger", "other");
}

static void led(bool on) {
#if PIN_LED >= 0
  digitalWrite(PIN_LED, on ? HIGH : LOW);
#endif
}

static void wifiStart() {
  setCpuFrequencyMhz(CPU_MHZ_WIFI);
  WiFi.persistent(false);
  WiFi.mode(WIFI_OFF);                       // clean starting state, also after a software reboot
  WiFi.mode(settings.staSsid.isEmpty() ? WIFI_AP : WIFI_AP_STA);
  WiFi.setSleep(false);                      // no modem sleep, otherwise the page responds sluggishly
  WiFi.softAP(settings.apSsid.c_str(), settings.apPass.c_str());
  if (!settings.staSsid.isEmpty()) {
    WiFi.setAutoReconnect(true);
    WiFi.begin(settings.staSsid.c_str(), settings.staPass.c_str());
  }
  webStart();
  wifiOn = true;
  led(true);
  evlog(L("WLAN an (\"%s\", http://%s)", "Wi-Fi on (\"%s\", http://%s)"), settings.apSsid.c_str(), WiFi.softAPIP().toString().c_str());
}

// Switch Wi-Fi off completely. Auto-reconnect for the home Wi-Fi must be disabled FIRST: otherwise
// the Arduino core reacts to the disconnect event by connecting to the home Wi-Fi again, and the
// ESP stays reachable (even during light sleep) although the log says "Wi-Fi off".
static void wifiRadioOff() {
  WiFi.setAutoReconnect(false);
  WiFi.disconnect(true, false);
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_OFF);
  esp_wifi_stop();   // make sure the radio is really off
}

static void wifiStop() {
  webStop();
  wifiRadioOff();
  setCpuFrequencyMhz(CPU_MHZ_IDLE);
  wifiOn = false;
  led(false);
  evlog(L("WLAN aus", "Wi-Fi off"));
}

static void wifiManage() {
  if (webTouched()) wifiKeep(WIFI_WEB_KEEP_MIN * 60000UL);
  if (webMaintRequested()) { wifiKeep(WIFI_MAINT_MIN * 60000UL); evlog(L("WLAN bleibt %d min an", "Wi-Fi stays on for %d min"), WIFI_MAINT_MIN); }
  static uint32_t seenCmdMs = 0;
  // only in diagnostic mode: Wi-Fi after every heater command (to check the log)
  if (hi.lastCmdMs && hi.lastCmdMs != seenCmdMs) { seenCmdMs = hi.lastCmdMs; if (settings.diag) wifiKeep(WIFI_AFTER_CMD_MIN * 60000UL); }
  if (wifiOn && WiFi.softAPgetStationNum() > 0) wifiKeep(WIFI_CLIENT_KEEP_MIN * 60000UL);   // someone is connected
  if (hi.busAwake && settings.wifiBusMin) wifiKeep(settings.wifiBusMin * 60000UL);
  if (wifiWanted && (int32_t)(millis() - wifiUntil) >= 0) wifiWanted = false;
  if (webBusy()) wifiWanted = true;          // do not cut off an upload/reboot
  if (wifiWanted && !wifiOn) { if (!canBusy()) wifiStart(); }   // not in the middle of a transmit sequence (current spike)
  else if (!wifiWanted && wifiOn) wifiStop();
}

// ---------- Protection ----------
static void supervise() {
  uint32_t now = millis();
  if (canBusy()) return;

  // run-time limit (only for starts that came from us)
  if (hi.ownRun && settings.maxRunMin && now - hi.ownRunStartMs > settings.maxRunMin * 60000UL) {
    evlog(L("Laufzeitgrenze %u min erreicht -> Stopp", "Run-time limit of %u min reached -> stop"), settings.maxRunMin);
    canHeater(false, SRC_LIMIT);
    return;
  }

  // undervoltage: heater running (no matter who started it) and voltage too low for 60 s
  bool running = heaterRunningGuess();
  bool grace = hi.lastCmd == 1 && now - hi.lastCmdMs < UV_GRACE_MS;
  bool low = powerVbatValid() && powerVbat() < settings.vMinRun;
  if (running && low && !grace) {
    if (!uvSinceMs) uvSinceMs = now;
    if (now - uvSinceMs > UV_HOLD_MS && (!uvStopped || now - uvLastStopMs > UV_COOLDOWN_MS)) {
      evlog(L("Unterspannung %.2f V < %.2f V seit 60 s -> Stopp", "Undervoltage %.2f V < %.2f V for 60 s -> stop"), powerVbat(), settings.vMinRun);
      canHeater(false, SRC_VOLT);
      uvStopped = true; uvLastStopMs = now; uvSinceMs = 0;
    }
  } else {
    uvSinceMs = 0;
  }
}

// ---------- Sleep ----------
static void maybeSleep() {
  uint32_t now = millis();
  if (hi.busAwake || canBusy() || wifiWanted || wifiOn || webBusy()) return;

  // While a heater run started by us is active, the ESP stays awake (no light sleep).
  // Observation in testing: with the ESP awake the heater ran through, after a key start with the
  // ESP sleeping it switched off again by itself. Costs only a few mA compared to the heater itself.
  // Ends when 470 reports "off", at the run-time limit, or at the latest after AWAKE_HEATER_MAX_MIN.
  static bool heaterAwakeLogged = false;
  if (hi.ownRun && now - hi.lastCmdMs < AWAKE_HEATER_MAX_MIN * 60000UL) {
    if (!heaterAwakeLogged) {
      heaterAwakeLogged = true;
      evlog(L("Heizung laeuft (eigener Start) - ESP bleibt wach statt zu schlafen", "Heater running (own start) - ESP stays awake instead of sleeping"));
    }
    return;
  }
  if (heaterAwakeLogged) {
    heaterAwakeLogged = false;
    evlog(L("Heizungslauf beendet - ESP darf wieder schlafen", "Heater run ended - ESP may sleep again"));
  }
  if (now - awakeSinceMs < MIN_AWAKE_MS) return;
  if (hi.lastRxMs && now - hi.lastRxMs < BUS_QUIET_MS) return;

  // protection against constant wake-ups (e.g. CRX stuck low): then only wake by timer
  // Before v1.1.6 the ESP stayed in timer-only mode until it happened to see bus traffic on a timer
  // wake-up - possibly all night, and a key press in the morning could be missed.
  // Short bus wake-ups (a few frames, gone before the CAN driver is up) also count as "without frames".
  // Now: only one short timer sleep, then wake on CAN again.
  bool noFrame = hi.rxTotal == rxAtWake;
  if (noFrame) { noFrameWakes++; hrNoFrame++; } else noFrameWakes = 0;
  bool gpioWake = noFrameWakes < NOFRAME_WAKES_MAX;
  if (!gpioWake) { noFrameWakes = 0; hrTimer++; }
  if (now - hrSince >= 3600000UL) {
    if (hrSince) {
      char b[120];
      snprintf(b, sizeof(b), L("Stunde: %lu x aufgewacht, davon %lu ohne Rahmen, %lu x Timer-Schlaf, Schlafanteil %u %%", "Hour: woke %lu x, %lu without frames, %lu x timer sleep, asleep %u %%"),
               (unsigned long)hrWakes, (unsigned long)hrNoFrame, (unsigned long)hrTimer, (unsigned)appSleepPercent());
      plogLine(now, b);
    }
    hrSince = now; hrWakes = hrNoFrame = hrTimer = 0;
  }
  plogFlush();   // write queued log lines before sleeping

  // Safety check before sleeping: Wi-Fi must really be off (see wifiRadioOff)
  if (WiFi.getMode() != WIFI_OFF) {
    evlog(L("WLAN war trotz 'aus' noch aktiv (Modus %d) - schalte erneut ab", "Wi-Fi was still active despite 'off' (mode %d) - switching off again"), (int)WiFi.getMode());
    wifiRadioOff();
    return;
  }
  Serial.println("Sleeping...");
  uint32_t slept = powerSleep(gpioWake, gpioWake ? 0 : NOFRAME_SLEEP_S);
  sleepCount++;
  hrWakes++;
  sleepTotalMs += slept;
  awakeSinceMs = millis();
  rxAtWake = hi.rxTotal;
  Serial.printf("Woke up after %lu s\n", (unsigned long)(slept / 1000));
}

void setup() {
  Serial.begin(115200);
#if PIN_LED >= 0
  pinMode(PIN_LED, OUTPUT);
  led(false);
#endif
  esp_reset_reason_t rr = esp_reset_reason();
  resetRr = rr;
  if (rr != ESP_RST_POWERON && rr != ESP_RST_BROWNOUT) {
    // After a software reboot (OTA, reboot button) the ESP32 would otherwise reuse the stored RF
    // calibration. Observed in testing: Wi-Fi then hangs, but not after a power cycle.
    // Erase the stored calibration -> full recalibration when Wi-Fi starts (like after power-on).
    esp_phy_erase_cal_data_in_nvs();
  }
  settingsLoad();
  plogBegin(rr);
  evlog(L("Volvo XC70 Standheizung v%s startet (Grund: %s)", "Volvo XC70 parking heater v%s starting (reason: %s)"), FW_VERSION, appResetReason());
  powerBegin();
  canBegin();
  wifiKeep(WIFI_BOOT_MIN * 60000UL);
  awakeSinceMs = millis();
}

void loop() {
  canLoop();        // receive + transmit sequences, waits max. 5 ms for frames
  powerLoop();
  supervise();
  wifiManage();
  webLoop();
  plogLoop();
  maybeSleep();
}
