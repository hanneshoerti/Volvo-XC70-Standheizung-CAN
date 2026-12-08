// Kleine Weboberflaeche: Status, Start/Stopp, Einstellungen, Firmware-Update.
// Eingebauter WebServer (keine Zusatzbibliotheken), laeuft in loop().
#include "web.h"
#include "config.h"
#include "settings.h"
#include "can_ctrl.h"
#include "power.h"
#include "evlog.h"
#include "web_page.h"
#include <WiFi.h>
#include <WebServer.h>
#include <Update.h>
#include <math.h>

static WebServer server(80);
static bool running = false, routesSet = false;
static bool touched = false, maintReq = false;
static bool otaActive = false, rebootPending = false;
static uint32_t rebootAt = 0;

static void noCache() {   // wird von jedem Handler aufgerufen
  touched = true;           // jede Anfrage haelt das WLAN an
  server.sendHeader("Cache-Control", "no-store");
  server.sendHeader("Connection", "close");   // keine halboffenen Verbindungen nach Neustart
}

static void sendJson(const String &s) { noCache(); server.send(200, "application/json", s); }
static void sendMsg(bool ok, const char *msg) {
  String s = "{\"ok\":"; s += ok ? "true" : "false"; s += ",\"msg\":\""; s += msg; s += "\"}";
  sendJson(s);
}

static void jsonStr(String &o, const char *s) {
  o += '"';
  for (; *s; s++) {
    if (*s == '"' || *s == '\\') { o += '\\'; o += *s; }
    else if ((uint8_t)*s < 0x20) o += ' ';
    else o += *s;
  }
  o += '"';
}

static void handleStatus() {
  uint32_t now = millis();
  const char *why;
  bool guess = heaterRunningGuess(&why);
  bool fresh = hi.st470Ms && now - hi.st470Ms < 10000;
  const char *heat, *cls;
  if (!fresh) { heat = guess ? "laeuft (vermutet)" : "unbekannt"; cls = guess ? "on" : "unk"; }
  else if (hi.st470 == 0x08) { heat = "aus"; cls = "off"; }
  else if (hi.st470 == 0x09) { heat = "startet"; cls = "on"; }
  else if (is470Running(hi.st470)) { heat = "laeuft"; cls = "on"; }
  else { heat = "?"; cls = "unk"; }

  long limLeft = -1;
  if (hi.ownRun && settings.maxRunMin) {
    long l = (long)settings.maxRunMin * 60L - (long)((now - hi.ownRunStartMs) / 1000);
    limLeft = l < 0 ? 0 : l;
  }
  String o;
  o.reserve(3500);
  o += "{\"fw\":\"" FW_VERSION "\",\"heat\":\""; o += heat;
  o += "\",\"heatCls\":\""; o += cls;
  o += "\",\"st470\":"; o += hi.st470Ms ? (int)hi.st470 : -1;
  o += ",\"st470Age\":"; o += hi.st470Ms ? (long)((now - hi.st470Ms) / 1000) : -1L;
  o += ",\"guess\":"; o += guess ? "true" : "false";
  o += ",\"why\":"; jsonStr(o, why);
  o += ",\"result\":"; jsonStr(o, hi.result);
  o += ",\"cmdAgo\":"; o += hi.lastCmd ? (long)((now - hi.lastCmdMs) / 1000) : -1L;
  o += ",\"limLeft\":"; o += limLeft;
  o += ",\"maxRun\":"; o += settings.maxRunMin;
  o += ",\"vbat\":";
  if (powerVbatValid()) o += String(powerVbat(), 2); else o += "null";
  o += ",\"vbatLow\":"; o += powerStartAllowed() ? "false" : "true";
  o += ",\"bus\":"; o += hi.busAwake ? "true" : "false";
  o += ",\"canOk\":"; o += hi.canOk ? "true" : "false";
  o += ",\"rx\":"; o += hi.rxTotal;
  o += ",\"tx\":"; o += hi.txTotal;
  o += ",\"txFail\":"; o += hi.txFail;
  o += ",\"wifiLeft\":"; o += appWifiLeftS();
  o += ",\"sta\":\""; if (WiFi.status() == WL_CONNECTED) o += WiFi.localIP().toString(); o += "\"";
  o += ",\"up\":"; o += now / 1000;
  o += ",\"sleeps\":"; o += appSleepCount();
  o += ",\"sleepPct\":"; o += appSleepPercent();
  o += ",\"reset\":"; jsonStr(o, appResetReason());
  o += ",\"log\":[";
  uint32_t ms; const char *msg;
  for (size_t i = 0; evlogGet(i, ms, msg); i++) {
    if (i) o += ',';
    o += "{\"a\":"; o += (now - ms) / 1000; o += ",\"m\":"; jsonStr(o, msg); o += '}';
  }
  o += "]}";
  sendJson(o);
}

static void handleGetSettings() {
  String o = "{";
  o += "\"lamp\":"; o += settings.lampTrigger ? "true" : "false";
  o += ",\"maxRun\":"; o += settings.maxRunMin;
  o += ",\"wifiBus\":"; o += settings.wifiBusMin;
  o += ",\"vbatEn\":"; o += settings.vbatEnabled ? "true" : "false";
  o += ",\"vStart\":"; o += String(settings.vMinStart, 1);
  o += ",\"vRun\":"; o += String(settings.vMinRun, 1);
  o += ",\"vRef\":\"\"";
  o += ",\"apSsid\":"; jsonStr(o, settings.apSsid.c_str());
  o += ",\"staSsid\":"; jsonStr(o, settings.staSsid.c_str());
  o += "}";
  sendJson(o);
}

static void handlePostSettings() {
  bool wifiChanged = false;
  auto has = [](const char *k) { return server.hasArg(k); };
  auto str = [&](const char *k, String &dst, bool allowEmpty) {
    if (!has(k)) return;
    String v = server.arg(k);
    v.trim();
    if (!allowEmpty && v.isEmpty()) return;   // leeres Passwortfeld = unveraendert
    if (v != dst) { dst = v; wifiChanged = true; }
  };
  if (has("lamp")) settings.lampTrigger = server.arg("lamp") == "1";
  if (has("vbatEn")) settings.vbatEnabled = server.arg("vbatEn") == "1";
  if (has("maxRun")) settings.maxRunMin = constrain(server.arg("maxRun").toInt(), 0, 180);
  if (has("wifiBus")) settings.wifiBusMin = constrain(server.arg("wifiBus").toInt(), 0, 120);
  if (has("vStart")) { float v = server.arg("vStart").toFloat(); if (v >= 10.0f && v <= 13.0f) settings.vMinStart = v; }
  if (has("vRun")) { float v = server.arg("vRun").toFloat(); if (v >= 10.0f && v <= 13.0f) settings.vMinRun = v; }
  if (has("vRef") && server.arg("vRef").length()) {
    float ref = server.arg("vRef").toFloat(), raw = powerVbatUncal();
    if (ref > 8.0f && ref < 16.0f && raw > 5.0f) {
      float cal = ref / raw;
      if (cal > 0.5f && cal < 1.5f) { settings.vbatCal = cal; evlog("Spannung kalibriert: Faktor %.3f", cal); }
    }
  }
  str("apSsid", settings.apSsid, false);
  String apPass = settings.apPass;
  str("apPass", apPass, false);
  if (apPass.length() >= 8) settings.apPass = apPass;
  str("staSsid", settings.staSsid, true);
  str("staPass", settings.staPass, false);
  settingsSave();
  evlog("Einstellungen gespeichert");
  noCache();
  server.send(200, "application/json", wifiChanged ? "{\"ok\":true,\"reboot\":true}" : "{\"ok\":true}");
}

static void handleHeater() {
  bool on = server.arg("on") == "1";
  if (on && !powerStartAllowed()) {
    char b[80];
    snprintf(b, sizeof(b), "Start abgelehnt: Batterie %.2f V", powerVbat());
    evlog("Web: %s", b);
    return sendMsg(false, b);
  }
  canHeater(on, SRC_WEB);
  sendMsg(true, on ? "Start gesendet" : "Stopp gesendet");
}

static void setupRoutes() {
  server.on("/", HTTP_GET, []() { noCache(); server.send(200, "text/html", INDEX_HTML); });
  server.on("/api/status", HTTP_GET, handleStatus);
  server.on("/api/settings", HTTP_GET, handleGetSettings);
  server.on("/api/settings", HTTP_POST, handlePostSettings);
  server.on("/api/heater", HTTP_POST, handleHeater);
  server.on("/api/blink", HTTP_POST, []() {
    canBlink(BLINK_START_N, BLINK_START_ON, BLINK_START_OFF);
    sendMsg(true, "Blinker-Test gesendet");
  });
  server.on("/api/wifi", HTTP_POST, []() {
    maintReq = true;
    sendMsg(true, "WLAN bleibt 30 min an");
  });
  server.on("/api/reboot", HTTP_POST, []() {
    sendMsg(true, "Neustart...");
    rebootPending = true; rebootAt = millis() + 1500;
  });
  server.on("/update", HTTP_POST,
    []() {
      bool ok = !Update.hasError();
      noCache();
      server.send(ok ? 200 : 500, "text/plain", ok ? "OK, starte neu" : Update.errorString());
      otaActive = false;
      if (ok) { rebootPending = true; rebootAt = millis() + 1500; }
    },
    []() {
      HTTPUpload &u = server.upload();
      if (u.status == UPLOAD_FILE_START) {
        otaActive = true;
        evlog("Firmware-Upload %s", u.filename.c_str());
        if (!Update.begin(UPDATE_SIZE_UNKNOWN, U_FLASH)) evlog("OTA-Fehler: %s", Update.errorString());
      } else if (u.status == UPLOAD_FILE_WRITE) {
        if (Update.isRunning() && Update.write(u.buf, u.currentSize) != u.currentSize) evlog("OTA-Schreibfehler: %s", Update.errorString());
        touched = true;
      } else if (u.status == UPLOAD_FILE_END) {
        if (Update.end(true)) evlog("Firmware-Upload fertig (%u Byte)", (unsigned)u.totalSize);
        else evlog("OTA-Fehler: %s", Update.errorString());
      } else if (u.status == UPLOAD_FILE_ABORTED) {
        Update.abort();
        otaActive = false;
        evlog("Firmware-Upload abgebrochen");
      }
    });
  server.on("/favicon.ico", HTTP_GET, []() { server.send(204); });
  server.onNotFound([]() {
    // Captive-Portal-artig: alles Unbekannte auf die Startseite
    server.sendHeader("Location", "/");
    noCache();
    server.send(302, "text/plain", "");
  });
}

void webStart() {
  if (!routesSet) { setupRoutes(); routesSet = true; }
  if (!running) { server.begin(); running = true; }
}

void webStop() {
  if (running) { server.stop(); running = false; }
}

void webLoop() {
  if (rebootPending && (int32_t)(millis() - rebootAt) >= 0) {
    if (!canBusy()) {   // nicht mitten im Blinken/Senden neu starten
      evlog("Neustart");
      Serial.flush();
      ESP.restart();
    }
  }
  if (!running) return;
  server.handleClient();
}

bool webBusy() { return otaActive || rebootPending; }

bool webTouched() {
  bool t = touched; touched = false; return t;
}

bool webMaintRequested() { bool m = maintReq; maintReq = false; return m; }
