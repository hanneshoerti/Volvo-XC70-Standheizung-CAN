#include "plog.h"
#include "config.h"
#include "settings.h"
#include "can_ctrl.h"
#include <LittleFS.h>
#include <Preferences.h>
#include <sys/time.h>
#include <time.h>

static bool fsOk = false;
static uint32_t bootNo = 0;
static SemaphoreHandle_t qMtx = nullptr;

// ---------- time ----------
static volatile bool timeKnown = false;
static volatile int tzOffMin = 0;

void plogSetTime(uint32_t epoch, int tzMin) {
  if (epoch < 1700000000UL) return;   // implausible
  struct timeval now; gettimeofday(&now, nullptr);
  bool first = !timeKnown;
  long diff = (long)epoch - (long)now.tv_sec;
  tzOffMin = constrain(tzMin, -14 * 60, 14 * 60);
  if (first || diff > 5 || diff < -5) {
    struct timeval tv = {(time_t)epoch, 0};
    settimeofday(&tv, nullptr);
    timeKnown = true;
    if (first) {
      // logged so that lines from before (with uptime only) can be assigned to a time later
      char b[24]; plogFormatTime(millis(), b, sizeof(b));
      char line[80]; snprintf(line, sizeof(line), "%s %s (+%lus)", L("Uhrzeit vom Browser:", "Time from browser:"), b, (unsigned long)(millis() / 1000));
      plogLine(millis(), line);
    }
  }
}
bool plogTimeKnown() { return timeKnown; }

void plogFormatTime(uint32_t ms, char *out, size_t n) {
  uint32_t ago = (millis() - ms) / 1000;
  if (timeKnown) {
    time_t t = time(nullptr) - (time_t)ago + (time_t)tzOffMin * 60;
    struct tm tmv; gmtime_r(&t, &tmv);
    snprintf(out, n, "%02d.%02d. %02d:%02d:%02d", tmv.tm_mday, tmv.tm_mon + 1, tmv.tm_hour, tmv.tm_min, tmv.tm_sec);
  } else {
    uint32_t s = ms / 1000;
    snprintf(out, n, "+%02lu:%02lu:%02lu", (unsigned long)(s / 3600), (unsigned long)(s / 60 % 60), (unsigned long)(s % 60));
  }
}

// ---------- line queue -> log.txt ----------
static const size_t Q_SIZE = 4096;
static char q[Q_SIZE];
static size_t qLen = 0;
static uint32_t qDropped = 0, lastFlushMs = 0;
static volatile bool clearReq = false, recReq = false;

void plogLine(uint32_t ms, const char *line) {
  if (!settings.diag) return;   // diagnostic mode off: nothing is written to the flash
  if (!qMtx) qMtx = xSemaphoreCreateMutex();
  char ts[24]; plogFormatTime(ms, ts, sizeof(ts));
  char b[160];
  int n = snprintf(b, sizeof(b), "#%lu %s  %s\n", (unsigned long)bootNo, ts, line);
  if (n <= 0) return;
  if (n >= (int)sizeof(b)) n = sizeof(b) - 1;
  xSemaphoreTake(qMtx, portMAX_DELAY);
  if (qLen + n < Q_SIZE) { memcpy(q + qLen, b, n); qLen += n; } else qDropped++;
  xSemaphoreGive(qMtx);
}

static void rotateIfNeeded() {
  File f = LittleFS.open("/log.txt", "r");
  size_t sz = f ? f.size() : 0;
  if (f) f.close();
  if (sz < PLOG_FILE_MAX) return;
  LittleFS.remove("/log1.txt");
  LittleFS.rename("/log.txt", "/log1.txt");
}

void plogFlush() {
  if (!fsOk || !qMtx) return;
  static char copy[Q_SIZE];
  size_t n;
  uint32_t dropped;
  xSemaphoreTake(qMtx, portMAX_DELAY);
  n = qLen; memcpy(copy, q, n); qLen = 0; dropped = qDropped; qDropped = 0;
  xSemaphoreGive(qMtx);
  lastFlushMs = millis();
  if (!n && !dropped) return;
  rotateIfNeeded();
  File f = LittleFS.open("/log.txt", "a");
  if (!f) return;
  f.write((const uint8_t *)copy, n);
  if (dropped) f.printf("#%lu (%lu Zeilen verloren / lines lost)\n", (unsigned long)bootNo, (unsigned long)dropped);
  f.close();
}

bool plogReady() { return fsOk; }
uint32_t plogBootNo() { return bootNo; }

// ---------- flight recorder ----------
struct RecEnt { uint32_t ms; uint16_t id; uint8_t flags; uint8_t dlc; uint8_t d[8]; };
enum : uint8_t { RF_TX = 1, RF_EXT = 2, RF_WAKE = 4, RF_SLEEP = 8 };
static const int REC_N = 1024;
static RecEnt ring[REC_N];
static uint32_t ringHead = 0;   // entries written in total
static uint32_t sessWakeMs = 0;
static uint8_t l0B0 = 0xFF, l06C = 0xFF, l470[8], l180[2] = {0xFF, 0xFF}; static bool has470 = false; static uint32_t l470Ms = 0;
static const int SEEN_N = 64;
static uint32_t seenIds[SEEN_N]; static int nSeen = 0;

static void put(uint32_t ms, uint32_t id, uint8_t flags, uint8_t dlc, const uint8_t *d) {
  RecEnt &e = ring[ringHead % REC_N];
  e.ms = ms; e.id = (uint16_t)(id & 0xFFFF); e.flags = flags; e.dlc = dlc > 8 ? 8 : dlc;
  if (d && e.dlc) memcpy(e.d, d, e.dlc);
  ringHead++;
}

void recFrame(uint32_t id, bool ext, uint8_t dlc, const uint8_t *d, bool ownTx) {
  if (!settings.diag) return;
  uint32_t now = millis();
  uint8_t fl = (ownTx ? RF_TX : 0) | (ext ? RF_EXT : 0);
  bool keep = false;
  if (!ext && dlc == 8) {
    if (id == 0x0B0) { keep = ownTx || d[2] != l0B0; if (!ownTx) l0B0 = d[2]; }
    else if (id == 0x470) {
      keep = !has470 || d[6] != l470[6] || now - l470Ms >= 1000;
      if (keep) { memcpy(l470, d, 8); has470 = true; l470Ms = now; }
    }
    // 180 is cyclic (~16/s): only changes of bytes 1-2 (byte 2 = key button), otherwise it fills the buffer
    else if (id == 0x180) { keep = d[0] != l180[0] || d[1] != l180[1]; l180[0] = d[0]; l180[1] = d[1]; }
    else if (id == 0x06C) { keep = d[3] != l06C; l06C = d[3]; }
  }
  if (!keep && !ownTx) {
    // first frame of every other ID in this bus session: shows which ECUs woke up, and in which order
    int i = 0;
    while (i < nSeen && seenIds[i] != id) i++;
    if (i == nSeen && nSeen < SEEN_N) { seenIds[nSeen++] = id; keep = true; }
  }
  if (keep) put(now, id, fl, dlc, d);
}

void recBusState(bool awake) {
  if (!settings.diag) return;
  uint32_t now = millis();
  put(now, 0, awake ? RF_WAKE : RF_SLEEP, 0, nullptr);
  if (awake) sessWakeMs = now;
  else { l0B0 = l06C = l180[0] = l180[1] = 0xFF; has470 = false; nSeen = 0; }
}

// pending recording
static bool recPending = false;
static uint32_t recFirstMs = 0, recDueMs = 0, recStartMs = 0;
static char recReason[96];

void recTrigger(const char *reason) {
  if (!settings.diag) return;
  uint32_t now = millis();
  if (!recPending) {
    recPending = true; recFirstMs = now;
    recStartMs = (hi.busAwake && now - sessWakeMs < REC_PRE_MS) ? sessWakeMs - 500 : now - REC_PRE_MS;
    snprintf(recReason, sizeof(recReason), "%s", reason);
  } else if (strlen(recReason) + strlen(reason) + 4 < sizeof(recReason)) {
    strcat(recReason, " + "); strcat(recReason, reason);
  }
  recDueMs = now + REC_POST_MS;
  if (recDueMs - recFirstMs > REC_MAX_MS) recDueMs = recFirstMs + REC_MAX_MS;
}

static uint32_t nextRecNo = 1;

static void pruneRecs() {
  // keep at most REC_KEEP recordings and enough free space for the log
  for (int guard = 0; guard < 40; guard++) {
    File dir = LittleFS.open("/rec");
    if (!dir) return;
    int count = 0; String oldest; uint32_t oldestNo = 0xFFFFFFFF;
    for (File f = dir.openNextFile(); f; f = dir.openNextFile()) {
      String n = f.name();
      int p = n.lastIndexOf('r');
      uint32_t no = p >= 0 ? (uint32_t)n.substring(p + 1).toInt() : 0;
      count++;
      if (no < oldestNo) { oldestNo = no; oldest = n; }
      f.close();
    }
    dir.close();
    size_t freeB = LittleFS.totalBytes() - LittleFS.usedBytes();
    if (count == 0 || (count <= REC_KEEP && freeB >= PLOG_MIN_FREE)) return;
    if (!oldest.startsWith("/")) oldest = "/rec/" + oldest;
    LittleFS.remove(oldest);
  }
}

static void hexd(char *o, const uint8_t *d, uint8_t n) {
  for (int i = 0; i < n; i++) sprintf(o + i * 3, "%02X ", d[i]);
  o[n ? n * 3 - 1 : 0] = 0;
}

// event lines of the RAM log within the window (newest first there)
#include "evlog.h"

static void writeRecording() {
  recPending = false;
  pruneRecs();
  char path[24]; snprintf(path, sizeof(path), "/rec/r%04lu.txt", (unsigned long)nextRecNo);
  File f = LittleFS.open(path, "w");
  if (!f) return;
  nextRecNo++;
  char ts[24]; plogFormatTime(recFirstMs, ts, sizeof(ts));
  f.printf("Aufzeichnung / recording %s  FW %s  Boot #%lu  %s\n", path + 5, FW_VERSION, (unsigned long)bootNo, ts);
  f.printf("Grund / reason: %s\n", recReason);
  f.printf("Zeit relativ zum Ausloeser (s) / time relative to the trigger (s). TX = vom ESP gesendet / sent by the ESP\n");
  f.printf("470 Byte7 low nibble: 8 aus/off, 9 startet/starting, A/D laeuft/running\n\n");

  // collect ring entries within the window (oldest first)
  uint32_t avail = ringHead < (uint32_t)REC_N ? ringHead : REC_N;
  uint32_t first = ringHead - avail;
  bool truncated = avail == (uint32_t)REC_N && (int32_t)(ring[first % REC_N].ms - recStartMs) > 0;
  if (truncated) f.printf("(Anfang fehlt - Puffer voll / beginning missing - buffer full)\n");

  // event lines from RAM (max. 40, newest first) -> copy in chronological order
  struct Ev { uint32_t ms; char m[96]; };
  static Ev evs[40]; int nEv = 0;
  evlogLock();
  uint32_t ms; const char *msg;
  for (size_t i = 0; nEv < 40 && evlogGet(i, ms, msg); i++) {
    if ((int32_t)(ms - recStartMs) < 0) break;
    if ((int32_t)(ms - recDueMs) > 0) continue;
    evs[nEv].ms = ms; strncpy(evs[nEv].m, msg, sizeof(evs[nEv].m) - 1); evs[nEv].m[sizeof(evs[nEv].m) - 1] = 0; nEv++;
  }
  evlogUnlock();
  int ei = nEv - 1;   // oldest event

  int lines = 0;
  auto rel = [](uint32_t ms, char *o, size_t n) {
    int32_t d = (int32_t)(ms - recFirstMs);
    snprintf(o, n, "%c%3ld.%03ld", d < 0 ? '-' : '+', (long)(abs(d) / 1000), (long)(abs(d) % 1000));
  };
  char t[16], h[25];
  for (uint32_t k = first; k < ringHead && lines < REC_MAX_LINES; k++) {
    const RecEnt &e = ring[k % REC_N];
    if ((int32_t)(e.ms - recStartMs) < 0) continue;
    if ((int32_t)(e.ms - recDueMs) > 0) break;
    while (ei >= 0 && (int32_t)(evs[ei].ms - e.ms) <= 0) { rel(evs[ei].ms, t, sizeof(t)); f.printf("%s  *** %s\n", t, evs[ei].m); ei--; lines++; }
    rel(e.ms, t, sizeof(t));
    if (e.flags & RF_WAKE) f.printf("%s  --- Bus wach / bus awake ---\n", t);
    else if (e.flags & RF_SLEEP) f.printf("%s  --- Bus schlaeft / bus asleep ---\n", t);
    else { hexd(h, e.d, e.dlc); f.printf("%s  %s %03X %s\n", t, (e.flags & RF_TX) ? "TX" : "RX", e.id, h); }
    lines++;
  }
  while (ei >= 0 && lines < REC_MAX_LINES) { rel(evs[ei].ms, t, sizeof(t)); f.printf("%s  *** %s\n", t, evs[ei].m); ei--; lines++; }
  if (lines >= REC_MAX_LINES) f.printf("(gekuerzt / truncated)\n");
  f.printf("\nStatus: 470=%02X, Bus %s, rx=%lu tx=%lu txFail=%lu\n", hi.st470, hi.busAwake ? "wach/awake" : "schlaeft/asleep",
           (unsigned long)hi.rxTotal, (unsigned long)hi.txTotal, (unsigned long)hi.txFail);
  f.close();
  Serial.printf("Recording %s written (%d lines)\n", path, lines);
}

// ---------- setup / loop ----------
static void scanRecNo() {
  File dir = LittleFS.open("/rec");
  if (!dir) { LittleFS.mkdir("/rec"); return; }
  for (File f = dir.openNextFile(); f; f = dir.openNextFile()) {
    String n = f.name();
    int p = n.lastIndexOf('r');
    uint32_t no = p >= 0 ? (uint32_t)n.substring(p + 1).toInt() : 0;
    if (no >= nextRecNo) nextRecNo = no + 1;
    f.close();
  }
  dir.close();
}

void plogBegin(uint32_t resetReason) {
  (void)resetReason;
  if (!qMtx) qMtx = xSemaphoreCreateMutex();
  Preferences p;
  p.begin("plog", false);
  bootNo = p.getUInt("boot", 0) + 1;
  p.putUInt("boot", bootNo);
  p.end();
  // partition "spiffs" (partition scheme "Minimal SPIFFS (1.9MB APP with OTA/190KB SPIFFS)"), formatted on first use
  fsOk = LittleFS.begin(true, "/littlefs", 5, "spiffs");
  if (fsOk) scanRecNo();
  Serial.printf("Long-term log: %s, boot #%lu\n", fsOk ? "ok" : "NOT available", (unsigned long)bootNo);
}

void plogLoop() {
  if (!fsOk) { if (qMtx) { xSemaphoreTake(qMtx, portMAX_DELAY); qLen = 0; xSemaphoreGive(qMtx); } return; }
  uint32_t now = millis();
  if (clearReq) {
    clearReq = false;
    File dir = LittleFS.open("/rec");
    if (dir) {
      String names[40]; int n = 0;
      for (File f = dir.openNextFile(); f && n < 40; f = dir.openNextFile()) { String nm = f.name(); if (!nm.startsWith("/")) nm = "/rec/" + nm; names[n++] = nm; f.close(); }
      dir.close();
      for (int i = 0; i < n; i++) LittleFS.remove(names[i]);
    }
    LittleFS.remove("/log.txt"); LittleFS.remove("/log1.txt");
    plogLine(now, L("Langzeit-Log geloescht", "Long-term log cleared"));
  }
  if (!settings.diag) recPending = false;
  if (recReq) { recReq = false; recTrigger(L("manuell (Webseite)", "manual (web page)")); }
  if (canBusy()) return;   // never write the flash while a transmit sequence is running
  if (recPending && (int32_t)(now - recDueMs) >= 0) { plogFlush(); writeRecording(); return; }
  if (qLen && (now - lastFlushMs > PLOG_FLUSH_MS || qLen > Q_SIZE / 2)) plogFlush();
}

// ---------- web ----------
bool plogValidName(const String &n) {
  if (n.length() == 0 || n.length() > 20 || n.indexOf("..") >= 0) return false;
  for (size_t i = 0; i < n.length(); i++) {
    char c = n[i];
    if (!(isalnum((unsigned char)c) || c == '.' || c == '/' || c == '_' || c == '-')) return false;
  }
  return n == "log.txt" || n == "log1.txt" || n.startsWith("rec/r");
}

String plogFilesJson() {
  String o = "{\"fs\":"; o += fsOk ? "true" : "false";
  o += ",\"boot\":"; o += bootNo;
  o += ",\"time\":"; o += timeKnown ? "true" : "false";
  if (fsOk) {
    o += ",\"total\":"; o += (uint32_t)LittleFS.totalBytes();
    o += ",\"used\":"; o += (uint32_t)LittleFS.usedBytes();
  }
  o += ",\"pending\":"; o += recPending ? "true" : "false";
  o += ",\"files\":[";
  bool firstF = true;
  if (fsOk) {
    const char *logs[] = {"log.txt", "log1.txt"};
    for (const char *ln : logs) {
      File f = LittleFS.open(String("/") + ln, "r");
      if (!f) continue;
      o += firstF ? "" : ","; firstF = false;
      o += "{\"n\":\""; o += ln; o += "\",\"s\":"; o += (uint32_t)f.size(); o += "}";
      f.close();
    }
    File dir = LittleFS.open("/rec");
    if (dir) {
      for (File f = dir.openNextFile(); f; f = dir.openNextFile()) {
        String nm = f.name(); int p = nm.lastIndexOf('/'); if (p >= 0) nm = nm.substring(p + 1);
        o += firstF ? "" : ","; firstF = false;
        o += "{\"n\":\"rec/"; o += nm; o += "\",\"s\":"; o += (uint32_t)f.size(); o += "}";
        f.close();
      }
      dir.close();
    }
  }
  o += "]}";
  return o;
}

void plogRequestClear() { clearReq = true; }
void plogRequestRec() { recReq = true; }
