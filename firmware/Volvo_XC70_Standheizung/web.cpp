// Small web UI: status, start/stop, settings, firmware update. German/English.
// Asynchronous web server (ESP32Async, as in the sniffer): requests run in their own task,
// a slow or hanging browser blocks neither other requests nor the CAN part.
// Texts generated here (status, messages, event log) follow settings.lang; the static page
// translates itself in the browser.
#include "web.h"
#include "config.h"
#include "settings.h"
#include "can_ctrl.h"
#include "power.h"
#include "evlog.h"
#include "web_page.h"
#include "busmon.h"
#include "plog.h"
#include <LittleFS.h>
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
  evlog(L("OTA-Fehler bei %s", "OTA error at %s"), b);
}

static void sendText(AsyncWebServerRequest *r, int code, const char *type, const String &body) {
  touched = true;   // every request keeps Wi-Fi on
  AsyncWebServerResponse *res = r->beginResponse(code, type, body);
  res->addHeader("Cache-Control", "no-store");
  res->addHeader("Connection", "close");   // no dead keep-alive connections after a reboot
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
    if (is470Off(hi.st470)) { heat = L("aus", "off"); cls = "off"; }
    else if (heat470(hi.st470) == 0x09) { heat = L("startet", "starting"); cls = "on"; }
    else if (is470Running(hi.st470)) { heat = L("laeuft", "running"); cls = "on"; }
    else { heat = "?"; cls = "unk"; }
  } else if (hi.st470Ms && now - hi.st470Ms < STAT470_VALID_MS && !(hi.lastCmd && now - hi.lastCmdMs < HEATER_OWN_CMD_MS)) {
    // Bus asleep: the heater keeps running without the bus, so show the last reported state
    if (is470Running(hi.st470)) { heat = L("laeuft (zuletzt gemeldet)", "running (last reported)"); cls = "on"; }
    else { heat = L("aus (zuletzt gemeldet)", "off (last reported)"); cls = "off"; }
  } else if (guess) { heat = L("laeuft (vermutet)", "running (assumed)"); cls = "on"; }
  else { heat = L("unbekannt", "unknown"); cls = "unk"; }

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
  o += ",\"lang\":"; o += (int)settings.lang;
  o += ",\"diag\":"; o += settings.diag ? "true" : "false";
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
  o += ",\"lang\":"; o += (int)settings.lang;
  o += ",\"diag\":"; o += settings.diag ? "true" : "false";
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
    if (!allowEmpty && v.isEmpty()) return;   // empty password field = unchanged
    if (v != dst) { dst = v; wifiChanged = true; }
  };
  if (has("lang")) { int l = arg("lang").toInt(); if (l == 0 || l == 1) settings.lang = (uint8_t)l; }
  if (has("lamp")) settings.lampTrigger = arg("lamp") == "1";
  if (has("diag")) {
    bool d = arg("diag") == "1";
    if (d != settings.diag) {
      if (!d) evlog(L("Diagnosemodus aus", "Diagnostic mode off"));   // logged while still on
      settings.diag = d;
      if (d) evlog(L("Diagnosemodus an", "Diagnostic mode on"));
    }
  }
  if (has("vbatEn")) settings.vbatEnabled = arg("vbatEn") == "1";
  if (has("maxRun")) settings.maxRunMin = constrain(arg("maxRun").toInt(), 0, 180);
  if (has("wifiBus")) settings.wifiBusMin = constrain(arg("wifiBus").toInt(), 0, 120);
  if (has("vStart")) { float v = arg("vStart").toFloat(); if (v >= 10.0f && v <= 13.0f) settings.vMinStart = v; }
  if (has("vRun")) { float v = arg("vRun").toFloat(); if (v >= 10.0f && v <= 13.0f) settings.vMinRun = v; }
  if (has("vRef") && arg("vRef").length()) {
    float ref = arg("vRef").toFloat(), raw = powerVbatUncal();
    if (ref > 8.0f && ref < 16.0f && raw > 5.0f) {
      float cal = ref / raw;
      if (cal > 0.5f && cal < 1.5f) { settings.vbatCal = cal; evlog(L("Spannung kalibriert: Faktor %.3f", "Voltage calibrated: factor %.3f"), cal); }
    }
  }
  str("apSsid", settings.apSsid, false);
  String apPass = settings.apPass;
  str("apPass", apPass, false);
  if (apPass.length() >= 8) settings.apPass = apPass;
  str("staSsid", settings.staSsid, true);
  str("staPass", settings.staPass, false);
  settingsSave();
  evlog(L("Einstellungen gespeichert", "Settings saved"));
  sendJson(r, wifiChanged ? "{\"ok\":true,\"reboot\":true}" : "{\"ok\":true}");
}

static void handleHeater(AsyncWebServerRequest *r) {
  bool on = r->hasParam("on") && r->getParam("on")->value() == "1";
  if (on && !powerStartAllowed()) {
    char b[80];
    snprintf(b, sizeof(b), L("Start abgelehnt: Batterie %.2f V", "Start refused: battery %.2f V"), powerVbat());
    evlog("Web: %s", b);
    return sendMsg(r, false, b);
  }
  canHeater(on, SRC_WEB);
  sendMsg(r, true, on ? L("Start gesendet", "Start sent") : L("Stopp gesendet", "Stop sent"));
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
  // diagnostics without JavaScript: http://<ip>/ping
  server.on("/ping", HTTP_GET, [](AsyncWebServerRequest *r) {
    char b[300];
    snprintf(b, sizeof(b), "pong\nfw=%s\nup=%lus\nheap=%lu min=%lu\nreset=%s\nsta=%s rssi=%d\nbus=%s rx=%lu\nwifiLeft=%lus\n",
             FW_VERSION, (unsigned long)(millis() / 1000), (unsigned long)ESP.getFreeHeap(), (unsigned long)ESP.getMinFreeHeap(),
             appResetReason(), WiFi.status() == WL_CONNECTED ? WiFi.localIP().toString().c_str() : "-",
             WiFi.status() == WL_CONNECTED ? WiFi.RSSI() : 0, hi.busAwake ? "awake" : "asleep",
             (unsigned long)hi.rxTotal, (unsigned long)appWifiLeftS());
    sendText(r, 200, "text/plain", b);
  });
  server.on("/api/status", HTTP_GET, handleStatus);
  server.on("/api/bus", HTTP_GET, [](AsyncWebServerRequest *r) { sendJson(r, busmonJson()); });
  // long-term log: file list, download, clear, manual recording, time from the browser
  server.on("/api/files", HTTP_GET, [](AsyncWebServerRequest *r) { sendJson(r, plogFilesJson()); });
  server.on("/api/file", HTTP_GET, [](AsyncWebServerRequest *r) {
    touched = true;
    String n = r->hasParam("n") ? r->getParam("n")->value() : String();
    if (!plogReady() || !plogValidName(n) || !LittleFS.exists("/" + n)) { r->send(404, "text/plain", "not found"); return; }
    r->send(LittleFS, "/" + n, "text/plain", r->hasParam("dl"));
  });
  server.on("/api/files/clear", HTTP_POST, [](AsyncWebServerRequest *r) {
    plogRequestClear();
    sendMsg(r, true, L("Langzeit-Log wird geloescht", "Long-term log is being cleared"));
  });
  server.on("/api/rec", HTTP_POST, [](AsyncWebServerRequest *r) {
    plogRequestRec();
    sendMsg(r, true, L("Aufzeichnung laeuft - Datei erscheint in ca. 60 s", "Recording - the file appears in approx. 60 s"));
  });
  server.on("/api/time", HTTP_POST, [](AsyncWebServerRequest *r) {
    if (r->hasParam("t", true)) plogSetTime((uint32_t)r->getParam("t", true)->value().toInt(), r->hasParam("tz", true) ? r->getParam("tz", true)->value().toInt() : 0);
    sendJson(r, "{\"ok\":true}");
  });
  server.on("/api/settings", HTTP_GET, handleGetSettings);
  server.on("/api/settings", HTTP_POST, handlePostSettings);
  server.on("/api/heater", HTTP_POST, handleHeater);
  server.on("/api/blink", HTTP_POST, [](AsyncWebServerRequest *r) {
    canBlink(BLINK_START_N, BLINK_START_ON, BLINK_START_OFF);
    sendMsg(r, true, L("Blinker-Test gesendet", "Indicator test sent"));
  });
  server.on("/api/wifi", HTTP_POST, [](AsyncWebServerRequest *r) {
    maintReq = true;
    sendMsg(r, true, L("WLAN bleibt 30 min an", "Wi-Fi stays on for 30 min"));
  });
  server.on("/api/reboot", HTTP_POST, [](AsyncWebServerRequest *r) {
    sendMsg(r, true, L("Neustart...", "Rebooting..."));
    rebootAt = millis() + 1500; rebootPending = true;
  });
  server.on("/update", HTTP_POST,
    [](AsyncWebServerRequest *r) {
      bool ok = otaOk && !Update.hasError();
      if (!ok && Update.isRunning()) Update.abort();
      otaActive = false;
      String msg = L("OK, starte neu", "OK, rebooting");
      if (!ok) { msg = L("Fehler: ", "Error: "); msg += otaErr; }
      sendText(r, ok ? 200 : 500, "text/plain", msg);
      if (ok) { rebootAt = millis() + 1500; rebootPending = true; }
    },
    [](AsyncWebServerRequest *r, const String &fn, size_t index, uint8_t *data, size_t len, bool final) {
      touched = true;
      otaLastMs = millis();
      if (index == 0) {
        // An aborted earlier upload leaves Update "running", then begin() fails without
        // an error text ("No Error"). So always clean up first.
        if (Update.isRunning()) { Update.abort(); evlog(L("OTA: alten, abgebrochenen Upload verworfen", "OTA: discarded old aborted upload")); }
        otaActive = true; otaOk = true; otaErr = "";
        evlog(L("Firmware-Upload %s", "Firmware upload %s"), fn.c_str());
        r->onDisconnect([]() {
          if (otaActive) { otaActive = false; if (Update.isRunning()) Update.abort(); evlog(L("OTA: Verbindung abgebrochen", "OTA: connection lost")); }
        });
        if (!Update.begin(UPDATE_SIZE_UNKNOWN, U_FLASH)) otaFail("begin");
      }
      if (!otaOk) return;
      if (len && Update.write(data, len) != len) { otaFail("write"); return; }
      if (final) {
        if (Update.end(true)) evlog(L("Firmware-Upload fertig (%u Byte)", "Firmware upload done (%u bytes)"), (unsigned)(index + len));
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
  // The server stays started (alternating end()/begin() is fragile with AsyncTCP). Without Wi-Fi nothing arrives anyway.
}

void webLoop() {
  // upload hanging (no data for 30 s): abort, otherwise it blocks every further attempt
  if (otaActive && millis() - otaLastMs > 30000) {
    otaActive = false;
    if (Update.isRunning()) Update.abort();
    evlog(L("OTA: Upload haengt seit 30 s - abgebrochen", "OTA: upload stalled for 30 s - aborted"));
  }
  if (rebootPending && (int32_t)(millis() - rebootAt) >= 0 && !canBusy()) {   // do not reboot in the middle of blinking
    evlog(L("Neustart", "Reboot"));
    plogFlush();
    Serial.flush();
    WiFi.disconnect(true);   // cleanly disconnect browser/router
    delay(200);
    ESP.restart();
  }
}

bool webBusy() { return otaActive || rebootPending; }
bool webTouched() { bool t = touched; touched = false; return t; }
bool webMaintRequested() { bool m = maintReq; maintReq = false; return m; }
