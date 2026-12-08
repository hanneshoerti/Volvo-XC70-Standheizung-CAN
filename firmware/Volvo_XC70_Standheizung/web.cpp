// Kleine Weboberflaeche: Status, Start/Stopp, Einstellungen, Firmware-Update.
// Asynchroner Webserver (ESP32Async, wie im Sniffer): Anfragen laufen in einem eigenen Task,
// ein langsamer oder haengender Browser blockiert weder andere Anfragen noch den CAN-Teil.
#include "web.h"
#include "config.h"
#include "settings.h"
#include "can_ctrl.h"
#include "power.h"
#include "evlog.h"
#include "web_page.h"
#include <WiFi.h>
#include <AsyncTCP.h>
#include <ESPAsyncWebServer.h>
#include <Update.h>
#include <math.h>

static AsyncWebServer server(80);
static bool running = false, routesSet = false;
static volatile bool touched = false, maintReq = false;
static volatile bool otaActive = false, rebootPending = false;
static volatile uint32_t rebootAt = 0;
static volatile bool otaOk = false;
static volatile uint32_t otaLastMs = 0;
static String otaErr;

static void otaFail(const char *step) {
  char b[96];
  snprintf(b, sizeof(b), "%s: %s (Code %u)", step, Update.errorString(), (unsigned)Update.getError());
  otaErr = b;
  otaOk = false;
  if (Update.isRunning()) Update.abort();
  evlog("OTA-Fehler bei %s", b);
}

static void sendText(AsyncWebServerRequest *r, int code, const char *type, const String &body) {
  touched = true;   // jede Anfrage haelt das WLAN an
  AsyncWebServerResponse *res = r->beginResponse(code, type, body);
  res->addHeader("Cache-Control", "no-store");
  res->addHeader("Connection", "close");   // keine Keep-Alive-Leichen nach einem Neustart
  r->send(res);
}
static void sendJson(AsyncWebServerRequest *r, const String &s) { sendText(r, 200, "application/json", s); }
static void sendMsg(AsyncWebServerRequest *r, bool ok, const char *msg) {
  String s = "{\"ok\":"; s += ok ? "true" : "false"; s += ",\"msg\":\""; s += msg; s += "\"}";
  sendJson(r, s);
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

static void handleStatus(AsyncWebServerRequest *r) {
  uint32_t now = millis();
  const char *why;
  bool guess = heaterRunningGuess(&why);
  bool fresh = hi.st470Ms && now - hi.st470Ms < 10000;
  const char *heat, *cls;
  if (fresh) {
    if (is470Off(hi.st470)) { heat = "aus"; cls = "off"; }
    else if (heat470(hi.st470) == 0x09) { heat = "startet"; cls = "on"; }
    else if (is470Running(hi.st470)) { heat = "laeuft"; cls = "on"; }
    else { heat = "?"; cls = "unk"; }
  } else if (guess) { heat = "laeuft (vermutet)"; cls = "on"; }
  else if (!hi.busAwake && hi.st470Ms) {
    // Bus schlaeft: eine laufende Heizung wuerde ihn wach halten -> aus
    heat = "aus (Bus schlaeft)"; cls = "off";
  } else { heat = "unbekannt"; cls = "unk"; }

  long limLeft = -1;
  if (hi.ownRun && settings.maxRunMin) {
    long l = (long)settings.maxRunMin * 60L - (long)((now - hi.ownRunStartMs) / 1000);
    limLeft = l < 0 ? 0 : l;
  }
  char result[sizeof(hi.result)];
  memcpy(result, hi.result, sizeof(result)); result[sizeof(result) - 1] = 0;
  String o;
  o.reserve(4500);
  o += "{\"fw\":\"" FW_VERSION "\",\"heat\":\""; o += heat;
  o += "\",\"heatCls\":\""; o += cls;
  o += "\",\"st470\":"; o += hi.st470Ms ? (int)hi.st470 : -1;
  o += ",\"st470Age\":"; o += hi.st470Ms ? (long)((now - hi.st470Ms) / 1000) : -1L;
  o += ",\"guess\":"; o += guess ? "true" : "false";
  o += ",\"why\":"; jsonStr(o, why);
  o += ",\"result\":"; jsonStr(o, result);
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
  evlogLock();
  uint32_t ms; const char *msg;
  for (size_t i = 0; evlogGet(i, ms, msg); i++) {
    if (i) o += ',';
    o += "{\"a\":"; o += (now - ms) / 1000; o += ",\"m\":"; jsonStr(o, msg); o += '}';
  }
  evlogUnlock();
  o += "]}";
  sendJson(r, o);
}

static void handleGetSettings(AsyncWebServerRequest *r) {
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
  sendJson(r, o);
}

static void handlePostSettings(AsyncWebServerRequest *r) {
  bool wifiChanged = false;
  auto has = [r](const char *k) { return r->hasParam(k, true); };
  auto arg = [r](const char *k) { return r->getParam(k, true)->value(); };
  auto str = [&](const char *k, String &dst, bool allowEmpty) {
    if (!has(k)) return;
    String v = arg(k);
    v.trim();
    if (!allowEmpty && v.isEmpty()) return;   // leeres Passwortfeld = unveraendert
    if (v != dst) { dst = v; wifiChanged = true; }
  };
  if (has("lamp")) settings.lampTrigger = arg("lamp") == "1";
  if (has("vbatEn")) settings.vbatEnabled = arg("vbatEn") == "1";
  if (has("maxRun")) settings.maxRunMin = constrain(arg("maxRun").toInt(), 0, 180);
  if (has("wifiBus")) settings.wifiBusMin = constrain(arg("wifiBus").toInt(), 0, 120);
  if (has("vStart")) { float v = arg("vStart").toFloat(); if (v >= 10.0f && v <= 13.0f) settings.vMinStart = v; }
  if (has("vRun")) { float v = arg("vRun").toFloat(); if (v >= 10.0f && v <= 13.0f) settings.vMinRun = v; }
  if (has("vRef") && arg("vRef").length()) {
    float ref = arg("vRef").toFloat(), raw = powerVbatUncal();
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
  sendJson(r, wifiChanged ? "{\"ok\":true,\"reboot\":true}" : "{\"ok\":true}");
}

static void handleHeater(AsyncWebServerRequest *r) {
  bool on = r->hasParam("on") && r->getParam("on")->value() == "1";
  if (on && !powerStartAllowed()) {
    char b[80];
    snprintf(b, sizeof(b), "Start abgelehnt: Batterie %.2f V", powerVbat());
    evlog("Web: %s", b);
    return sendMsg(r, false, b);
  }
  canHeater(on, SRC_WEB);
  sendMsg(r, true, on ? "Start gesendet" : "Stopp gesendet");
}

static void setupRoutes() {
  server.on("/", HTTP_GET, [](AsyncWebServerRequest *r) {
    touched = true;
    AsyncWebServerResponse *res = r->beginResponse(200, "text/html", INDEX_HTML_GZ, INDEX_HTML_GZ_LEN);
    res->addHeader("Content-Encoding", "gzip");
    res->addHeader("Cache-Control", "no-store");
    res->addHeader("Connection", "close");
    r->send(res);
  });
  // Diagnose ohne JavaScript: http://<ip>/ping
  server.on("/ping", HTTP_GET, [](AsyncWebServerRequest *r) {
    char b[300];
    snprintf(b, sizeof(b), "pong\nfw=%s\nup=%lus\nheap=%lu min=%lu\nreset=%s\nsta=%s rssi=%d\nbus=%s rx=%lu\nwifiLeft=%lus\n",
             FW_VERSION, (unsigned long)(millis() / 1000), (unsigned long)ESP.getFreeHeap(), (unsigned long)ESP.getMinFreeHeap(),
             appResetReason(), WiFi.status() == WL_CONNECTED ? WiFi.localIP().toString().c_str() : "-",
             WiFi.status() == WL_CONNECTED ? WiFi.RSSI() : 0, hi.busAwake ? "wach" : "schlaeft",
             (unsigned long)hi.rxTotal, (unsigned long)appWifiLeftS());
    sendText(r, 200, "text/plain", b);
  });
  server.on("/api/status", HTTP_GET, handleStatus);
  server.on("/api/settings", HTTP_GET, handleGetSettings);
  server.on("/api/settings", HTTP_POST, handlePostSettings);
  server.on("/api/heater", HTTP_POST, handleHeater);
  server.on("/api/blink", HTTP_POST, [](AsyncWebServerRequest *r) {
    canBlink(BLINK_START_N, BLINK_START_ON, BLINK_START_OFF);
    sendMsg(r, true, "Blinker-Test gesendet");
  });
  server.on("/api/wifi", HTTP_POST, [](AsyncWebServerRequest *r) {
    maintReq = true;
    sendMsg(r, true, "WLAN bleibt 30 min an");
  });
  server.on("/api/reboot", HTTP_POST, [](AsyncWebServerRequest *r) {
    sendMsg(r, true, "Neustart...");
    rebootAt = millis() + 1500; rebootPending = true;
  });
  server.on("/update", HTTP_POST,
    [](AsyncWebServerRequest *r) {
      bool ok = otaOk && !Update.hasError();
      if (!ok && Update.isRunning()) Update.abort();
      otaActive = false;
      String msg = "OK, starte neu";
      if (!ok) { msg = "Fehler: "; msg += otaErr; }
      sendText(r, ok ? 200 : 500, "text/plain", msg);
      if (ok) { rebootAt = millis() + 1500; rebootPending = true; }
    },
    [](AsyncWebServerRequest *r, const String &fn, size_t index, uint8_t *data, size_t len, bool final) {
      touched = true;
      otaLastMs = millis();
      if (index == 0) {
        // Ein abgebrochener frueherer Upload laesst Update "laufend" zurueck, dann scheitert begin()
        // ohne Fehlertext ("No Error"). Darum immer erst aufraeumen.
        if (Update.isRunning()) { Update.abort(); evlog("OTA: alten, abgebrochenen Upload verworfen"); }
        otaActive = true; otaOk = true; otaErr = "";
        evlog("Firmware-Upload %s", fn.c_str());
        r->onDisconnect([]() {
          if (otaActive) { otaActive = false; if (Update.isRunning()) Update.abort(); evlog("OTA: Verbindung abgebrochen"); }
        });
        if (!Update.begin(UPDATE_SIZE_UNKNOWN, U_FLASH)) otaFail("begin");
      }
      if (!otaOk) return;
      if (len && Update.write(data, len) != len) { otaFail("write"); return; }
      if (final) {
        if (Update.end(true)) evlog("Firmware-Upload fertig (%u Byte)", (unsigned)(index + len));
        else otaFail("end");
      }
    });
  server.on("/favicon.ico", HTTP_GET, [](AsyncWebServerRequest *r) { r->send(204); });
  server.onNotFound([](AsyncWebServerRequest *r) {
    if (r->method() == HTTP_GET) r->redirect("/");
    else r->send(404);
  });
}

void webStart() {
  if (!routesSet) { setupRoutes(); routesSet = true; }
  if (!running) { server.begin(); running = true; }
}

void webStop() {
  // Server bleibt gestartet (end()/begin() im Wechsel ist bei AsyncTCP heikel). Ohne WLAN kommt eh nichts an.
}

void webLoop() {
  // Upload haengt (keine Daten mehr seit 30 s): abbrechen, sonst blockiert er jeden weiteren Versuch
  if (otaActive && millis() - otaLastMs > 30000) {
    otaActive = false;
    if (Update.isRunning()) Update.abort();
    evlog("OTA: Upload haengt seit 30 s - abgebrochen");
  }
  if (rebootPending && (int32_t)(millis() - rebootAt) >= 0 && !canBusy()) {   // nicht mitten im Blinken neu starten
    evlog("Neustart");
    Serial.flush();
    WiFi.disconnect(true);   // Browser/Router sauber abmelden
    delay(200);
    ESP.restart();
  }
}

bool webBusy() { return otaActive || rebootPending; }
bool webTouched() { bool t = touched; touched = false; return t; }
bool webMaintRequested() { bool m = maintReq; maintReq = false; return m; }
