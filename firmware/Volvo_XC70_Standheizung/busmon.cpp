#include "busmon.h"
#include "settings.h"
#include "plog.h"

static const int MAX_IDS = 96, MAX_EV = 60, EV_LEN = 72;
struct IdRow { uint32_t id; uint32_t count; uint32_t lastMs; uint8_t dlc; uint8_t d[8]; bool ext; };
static IdRow rows[MAX_IDS];
static int nRows = 0;
static char ev[MAX_EV][EV_LEN];
static uint32_t evMs[MAX_EV];
static uint32_t evHead = 0;
static uint32_t lastFrameMs = 0;
static uint32_t frames = 0, fpsCount = 0, fpsStart = 0, fps = 0;
static uint8_t last0B0 = 0xFF, last470 = 0xFF, last180 = 0xFF, last06C = 0xFF;
static portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;

static void addEv(const char *fmt, ...) {
  char b[EV_LEN];
  va_list ap; va_start(ap, fmt); vsnprintf(b, sizeof(b), fmt, ap); va_end(ap);
  portENTER_CRITICAL(&mux);
  memcpy(ev[evHead % MAX_EV], b, EV_LEN);
  evMs[evHead % MAX_EV] = millis();
  evHead++;
  portEXIT_CRITICAL(&mux);
}

static void hex8(char *o, const uint8_t *d, uint8_t n) {
  for (int i = 0; i < n; i++) sprintf(o + i * 3, "%02X ", d[i]);
  o[n ? n * 3 - 1 : 0] = 0;
}

void busmonFrame(uint32_t id, bool ext, uint8_t dlc, const uint8_t *d, bool ownTx) {
  if (!settings.diag) return;   // diagnostic mode off: no bus monitor (saves CPU time)
  uint32_t now = millis();
  if (dlc > 8) dlc = 8;
  recFrame(id, ext, dlc, d, ownTx);
  if (!ownTx) {
    frames++; fpsCount++; lastFrameMs = now;
    if (now - fpsStart >= 1000) { fps = fpsCount * 1000 / (now - fpsStart); fpsCount = 0; fpsStart = now; }
    portENTER_CRITICAL(&mux);
    int i = 0;
    while (i < nRows && !(rows[i].id == id && rows[i].ext == ext)) i++;
    if (i == nRows && nRows < MAX_IDS) { rows[nRows] = {id, 0, 0, 0, {0}, ext}; nRows++; }
    if (i < nRows) { rows[i].count++; rows[i].lastMs = now; rows[i].dlc = dlc; memcpy(rows[i].d, d, dlc); }
    portEXIT_CRITICAL(&mux);
  }
  if (ext || dlc < 8) return;
  char h[25]; hex8(h, d, 8);
  const char *who = ownTx ? "ESP" : "Bus";
  // Changes of the relevant messages (not every frame)
  if (id == 0x0B0 && (ownTx || d[2] != last0B0)) { if (!ownTx) last0B0 = d[2]; addEv("%s 0B0 %s", who, h); }
  else if (id == 0x470 && !ownTx && d[6] != last470) { last470 = d[6]; addEv("Bus 470 %s", h); }
  else if (id == 0x180 && !ownTx && d[1] != last180) { last180 = d[1]; addEv("Bus 180 %s", h); }
  else if (id == 0x06C && d[3] != last06C) { last06C = d[3]; addEv("%s 06C %s", who, h); }
}

void busmonBusState(bool awake) {
  if (!settings.diag) return;
  recBusState(awake);
  addEv("%s", awake ? L("--- Bus wach ---", "--- bus awake ---") : L("--- Bus schlaeft ---", "--- bus asleep ---"));
  if (!awake) { last0B0 = last470 = last180 = last06C = 0xFF; }
}

String busmonJson() {
  uint32_t now = millis();
  String o;
  o.reserve(9000);
  o += "{\"fps\":"; o += (now - lastFrameMs > 1500) ? 0 : fps; o += ",\"frames\":"; o += frames; o += ",\"ids\":[";
  char b[96];
  portENTER_CRITICAL(&mux);
  int n = nRows;
  static IdRow copy[MAX_IDS];
  memcpy(copy, rows, sizeof(IdRow) * n);
  portEXIT_CRITICAL(&mux);
  for (int i = 0; i < n; i++) {
    char h[25]; hex8(h, copy[i].d, copy[i].dlc);
    snprintf(b, sizeof(b), "%s{\"id\":\"%0*lX\",\"n\":%lu,\"a\":%lu,\"d\":\"%s\"}", i ? "," : "", copy[i].ext ? 8 : 3,
             (unsigned long)copy[i].id, (unsigned long)copy[i].count, (unsigned long)((now - copy[i].lastMs) / 1000), h);
    o += b;
  }
  o += "],\"ev\":[";
  portENTER_CRITICAL(&mux);
  uint32_t h = evHead;
  uint32_t cnt = h < MAX_EV ? h : MAX_EV;
  static char evc[MAX_EV][EV_LEN]; static uint32_t evmc[MAX_EV];
  for (uint32_t i = 0; i < cnt; i++) { uint32_t k = (h - 1 - i) % MAX_EV; memcpy(evc[i], ev[k], EV_LEN); evmc[i] = evMs[k]; }
  portEXIT_CRITICAL(&mux);
  for (uint32_t i = 0; i < cnt; i++) {
    snprintf(b, sizeof(b), "%s{\"a\":%lu,\"m\":\"%s\"}", i ? "," : "", (unsigned long)((now - evmc[i]) / 100), evc[i]);
    o += b;
  }
  o += "]}";
  return o;
}
