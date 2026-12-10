// ============================================================
//  Volvo XC70 Standheizung  -  Firmware Version 1.0.10
//  (die Versionsnummer steht in config.h: FW_VERSION; sie wird beim
//   Start seriell ausgegeben und oben auf der Webseite angezeigt)
// ============================================================
// Volvo XC70 2008, MS-CAN 125 kbit/s
// ESP32 D1 Mini + SN65HVD230 an OBD Pin 3/11, Dauerplus Pin 16 ueber Step-Down.
//
// - 2x Lampentaste am Schluessel in 3 s: Heizung an/aus, Quittung per Spiegelblinker
//   (4x kurz = Start, 2x lang = Stopp, 6x ganz kurz = abgelehnt, Batterie zu schwach)
// - Leichtschlaf, solange der Bus schlaeft; jedes dominante Bit an CRX weckt in ca. 1 ms
// - WLAN nur nach dem Einstecken/Neustart fuer 5 min. Bleibt an, solange ein Geraet
//   verbunden ist oder die Seite benutzt wird; danach aus bis zum naechsten Einstecken.
//   Auf der Seite verlaengert der Knopf "WLAN 30 min an lassen" das WLAN (z. B. fuers Update).
//   Ausserdem 10 min nach jedem Heizungsbefehl (Schluessel/Web), um das Ereignis-Log anzusehen.
//   Optional (Einstellung, Standard aus): WLAN auch bei Busaktivitaet + Nachlauf.
// - CPU 80 MHz ohne WLAN, 160 MHz mit WLAN
// - Laufzeitbegrenzung fuer eigene, bestaetigte Starts; Unterspannungsschutz (optional, ADC an GPIO36)
#include <Arduino.h>
#include <WiFi.h>
#include <esp_system.h>
#include <esp_phy_init.h>
#include "config.h"
#include "settings.h"
#include "evlog.h"
#include "can_ctrl.h"
#include "power.h"
#include "web.h"

static bool wifiOn = false, wifiWanted = false;
static uint32_t wifiUntil = 0;
static uint32_t awakeSinceMs = 0, rxAtWake = 0, noFrameWakes = 0;
static uint32_t sleepCount = 0;
static uint64_t sleepTotalMs = 0;
static uint32_t uvSinceMs = 0, uvLastStopMs = 0;
static bool uvStopped = false;
static const char *resetReason = "?";

// ---------- WLAN ----------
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
const char *appResetReason() { return resetReason; }

static void led(bool on) {
#if PIN_LED >= 0
  digitalWrite(PIN_LED, on ? HIGH : LOW);
#endif
}

static void wifiStart() {
  setCpuFrequencyMhz(CPU_MHZ_WIFI);
  WiFi.persistent(false);
  WiFi.mode(WIFI_OFF);                       // sauberer Ausgangszustand, auch nach Software-Neustart
  WiFi.mode(settings.staSsid.isEmpty() ? WIFI_AP : WIFI_AP_STA);
  WiFi.setSleep(false);                      // kein Modem-Sleep, sonst reagiert die Seite traege
  WiFi.softAP(settings.apSsid.c_str(), settings.apPass.c_str());
  if (!settings.staSsid.isEmpty()) {
    WiFi.setAutoReconnect(true);
    WiFi.begin(settings.staSsid.c_str(), settings.staPass.c_str());
  }
  webStart();
  wifiOn = true;
  led(true);
  evlog("WLAN an (\"%s\", http://%s)", settings.apSsid.c_str(), WiFi.softAPIP().toString().c_str());
}

static void wifiStop() {
  webStop();
  WiFi.softAPdisconnect(true);
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
  setCpuFrequencyMhz(CPU_MHZ_IDLE);
  wifiOn = false;
  led(false);
  evlog("WLAN aus");
}

static void wifiManage() {
  if (webTouched()) wifiKeep(WIFI_WEB_KEEP_MIN * 60000UL);
  if (webMaintRequested()) { wifiKeep(WIFI_MAINT_MIN * 60000UL); evlog("WLAN bleibt %d min an", WIFI_MAINT_MIN); }
  static uint32_t seenCmdMs = 0;
  if (hi.lastCmdMs && hi.lastCmdMs != seenCmdMs) { seenCmdMs = hi.lastCmdMs; wifiKeep(WIFI_AFTER_CMD_MIN * 60000UL); }
  if (wifiOn && WiFi.softAPgetStationNum() > 0) wifiKeep(WIFI_CLIENT_KEEP_MIN * 60000UL);   // jemand ist verbunden
  if (hi.busAwake && settings.wifiBusMin) wifiKeep(settings.wifiBusMin * 60000UL);
  if (wifiWanted && (int32_t)(millis() - wifiUntil) >= 0) wifiWanted = false;
  if (webBusy()) wifiWanted = true;          // Upload/Neustart nicht abwuergen
  if (wifiWanted && !wifiOn) { if (!canBusy()) wifiStart(); }   // nicht mitten in eine Sende-Sequenz hinein (Stromspitze)
  else if (!wifiWanted && wifiOn) wifiStop();
}

// ---------- Schutzfunktionen ----------
static void supervise() {
  uint32_t now = millis();
  if (canBusy()) return;

  // Laufzeitbegrenzung (nur fuer Starts, die von uns kamen)
  if (hi.ownRun && settings.maxRunMin && now - hi.ownRunStartMs > settings.maxRunMin * 60000UL) {
    evlog("Laufzeitgrenze %u min erreicht -> Stopp", settings.maxRunMin);
    canHeater(false, SRC_LIMIT);
    return;
  }

  // Unterspannung: Heizung laeuft (egal wer sie gestartet hat) und Spannung 60 s zu niedrig
  bool running = heaterRunningGuess();
  bool grace = hi.lastCmd == 1 && now - hi.lastCmdMs < UV_GRACE_MS;
  bool low = powerVbatValid() && powerVbat() < settings.vMinRun;
  if (running && low && !grace) {
    if (!uvSinceMs) uvSinceMs = now;
    if (now - uvSinceMs > UV_HOLD_MS && (!uvStopped || now - uvLastStopMs > UV_COOLDOWN_MS)) {
      evlog("Unterspannung %.2f V < %.2f V seit 60 s -> Stopp", powerVbat(), settings.vMinRun);
      canHeater(false, SRC_VOLT);
      uvStopped = true; uvLastStopMs = now; uvSinceMs = 0;
    }
  } else {
    uvSinceMs = 0;
  }
}

// ---------- Schlafen ----------
static void maybeSleep() {
  uint32_t now = millis();
  if (hi.busAwake || canBusy() || wifiWanted || wifiOn || webBusy()) return;
  if (now - awakeSinceMs < MIN_AWAKE_MS) return;
  if (hi.lastRxMs && now - hi.lastRxMs < BUS_QUIET_MS) return;

  // Schutz gegen Dauer-Wecken (z. B. CRX haengt auf Low): dann nur noch per Timer aufwachen
  if (hi.rxTotal == rxAtWake) noFrameWakes++; else noFrameWakes = 0;
  bool gpioWake = noFrameWakes < NOFRAME_WAKES_MAX;
  if (noFrameWakes == NOFRAME_WAKES_MAX) evlog("Mehrfach ohne Busverkehr aufgewacht - wecke nur noch alle %d s", NOFRAME_SLEEP_S);

  Serial.println("Schlafe...");
  uint32_t slept = powerSleep(gpioWake, gpioWake ? 0 : NOFRAME_SLEEP_S);
  sleepCount++;
  sleepTotalMs += slept;
  awakeSinceMs = millis();
  rxAtWake = hi.rxTotal;
  Serial.printf("Aufgewacht nach %lu s\n", (unsigned long)(slept / 1000));
}

void setup() {
  Serial.begin(115200);
#if PIN_LED >= 0
  pinMode(PIN_LED, OUTPUT);
  led(false);
#endif
  esp_reset_reason_t rr = esp_reset_reason();
  resetReason = rr == ESP_RST_POWERON ? "Einschalten" : rr == ESP_RST_BROWNOUT ? "BROWNOUT (Spannungseinbruch!)" :
                rr == ESP_RST_PANIC ? "Absturz" : (rr == ESP_RST_INT_WDT || rr == ESP_RST_TASK_WDT || rr == ESP_RST_WDT) ? "Watchdog" :
                rr == ESP_RST_SW ? "Software-Neustart" : rr == ESP_RST_EXT ? "Reset-Taste" : "sonstiger";
  if (rr != ESP_RST_POWERON && rr != ESP_RST_BROWNOUT) {
    // Nach einem Software-Neustart (OTA, Neustart-Knopf) nimmt der ESP32 sonst die gespeicherte
    // Funk-Kalibrierung. Beobachtung im Test: danach haengt das WLAN, nach Stromlos-Machen nicht.
    // Gespeicherte Kalibrierung loeschen -> beim WLAN-Start wird komplett neu kalibriert (wie beim Einschalten).
    esp_phy_erase_cal_data_in_nvs();
  }
  settingsLoad();
  evlog("Volvo XC70 Standheizung v%s startet (Grund: %s)", FW_VERSION, resetReason);
  powerBegin();
  canBegin();
  wifiKeep(WIFI_BOOT_MIN * 60000UL);
  awakeSinceMs = millis();
}

void loop() {
  canLoop();        // Empfang + Sende-Sequenzen, wartet max. 5 ms auf Frames
  powerLoop();
  supervise();
  wifiManage();
  webLoop();
  maybeSleep();
}
