// CAN ueber den internen Controller (TWAI) + SN65HVD230.
// Normal im Listen-Only-Modus (sendet/quittiert nichts), nur zum Senden kurz Normalmodus.
#include "can_ctrl.h"
#include "config.h"
#include "settings.h"
#include "evlog.h"
#include "power.h"
#include <driver/twai.h>
#include <driver/gpio.h>
#include <esp_attr.h>

HeaterInfo hi;

// Ueberlebt einen Reset (nicht Stromausfall): war beim Reset gerade ein Blinker an?
#define BLINK_GUARD_MAGIC 0xB11AC06CUL
static RTC_NOINIT_ATTR uint32_t blinkGuard;

static bool installed = false, normalMode = false, autoNormal = false;
static uint32_t lastInstallTry = 0, lastStatusCheck = 0;

// Heizung
static volatile int heaterReq = 0;            // 1 = Start, 2 = Stopp
static volatile uint8_t heaterReqSrc = 0;
static int heaterLeft = 0;
static uint8_t heaterCode = 0;
static uint32_t heaterNext = 0, heaterWakeUntil = 0;
static uint32_t watchUntil = 0;
static bool heaterReadyWait = false;   // warten, bis das Heizungs-Steuergeraet bereit ist
static uint32_t retryAt = 0;          // Zeitpunkt fuer Start-Wiederholung (0 = keine)
static uint8_t retriesLeft = 0;
static uint32_t readyWaitSince = 0;
static bool watchStart = false;

// Lampentaste
static uint8_t prev180 = 0xFF;
static uint32_t lampFirstMs = 0;

// Blinker
static uint8_t tmpl06C[8] = {0x00, 0x38, 0x1C, 0x08, 0x31, 0xB5, 0x2F, 0x20};
static volatile int blinkReq = 0;
static volatile uint16_t blinkReqOn = BLINK_START_ON, blinkReqOff = BLINK_START_OFF;
static uint16_t blinkOnMs = 0, blinkOffMs = 0;
static int blinkPhases = 0, blinkTail = 0;
static uint32_t blinkTailDeadline = 0, blinkWakeUntil = 0, blinkPhaseEnd = 0, blinkNext = 0;
static bool blinkOn = false;
static uint8_t blinkAlive = 0;

static const char *srcName(uint8_t s) {
  return s == SRC_LAMP ? "Schluessel" : s == SRC_WEB ? "Web" : s == SRC_LIMIT ? "Laufzeitgrenze" : "Unterspannung";
}

// 470 Byte 7 ist ein Bitfeld: obere Bits (z. B. 0x40) haben andere Bedeutungen, die Heizung steckt im unteren Nibble.
// 08 = aus, 09 = startet, 0A/0D = laeuft (beobachtet; 48 = 08 + Bit 6)
uint8_t heat470(uint8_t v) { return v & 0x0F; }
bool is470Off(uint8_t v) { return heat470(v) == 0x08; }
bool is470Running(uint8_t v) { uint8_t h = heat470(v); return h == 0x09 || h == 0x0A || h == 0x0D; }

static inline bool after(uint32_t t) { return (int32_t)(millis() - t) >= 0; }

static void rsStandby(bool standby) {
#if PIN_CAN_RS >= 0
  gpio_set_level((gpio_num_t)PIN_CAN_RS, standby ? 1 : 0);
  gpio_set_direction((gpio_num_t)PIN_CAN_RS, GPIO_MODE_OUTPUT);
  if (!standby) delayMicroseconds(50);
#else
  (void)standby;
#endif
}

static void stopDriver() {
  if (!installed) return;
  twai_stop();
  // TX vor dem Abmelden fest auf "rezessiv" (High) legen, damit der Transceiver nie dominant treibt
  gpio_set_level((gpio_num_t)PIN_CAN_TX, 1);
  gpio_set_direction((gpio_num_t)PIN_CAN_TX, GPIO_MODE_OUTPUT);
  twai_driver_uninstall();
  installed = false;
}

static bool startDriver(bool normal) {
  stopDriver();
  gpio_hold_dis((gpio_num_t)PIN_CAN_TX);
  rsStandby(false);
  twai_timing_config_t t = TWAI_TIMING_CONFIG_125KBITS();
  twai_general_config_t g = TWAI_GENERAL_CONFIG_DEFAULT((gpio_num_t)PIN_CAN_TX, (gpio_num_t)PIN_CAN_RX,
                                                         normal ? TWAI_MODE_NORMAL : TWAI_MODE_LISTEN_ONLY);
  g.rx_queue_len = 64;
  g.tx_queue_len = 8;
  g.alerts_enabled = TWAI_ALERT_NONE;
  twai_filter_config_t f = TWAI_FILTER_CONFIG_ACCEPT_ALL();
  esp_err_t e = twai_driver_install(&g, &t, &f);
  if (e == ESP_OK) installed = true;
  if (e == ESP_OK) e = twai_start();
  if (e != ESP_OK) {
    evlog("CAN: Start fehlgeschlagen (%d)", (int)e);
    stopDriver();
    hi.canOk = false;
    return false;
  }
  normalMode = normal;
  hi.canOk = true;
  return true;
}

static void ensureNormal() {
  if (!normalMode || !installed) { startDriver(true); autoNormal = true; }
}

static bool tx(const twai_message_t &m, uint32_t waitMs) {
  bool ok = installed && twai_transmit(&m, pdMS_TO_TICKS(waitMs)) == ESP_OK;
  if (ok) hi.txTotal++; else hi.txFail++;
  return ok;
}

// 0B0 wird bei wachem Auto auch vom Kombiinstrument (DIM) zyklisch gesendet (Byte 3 = 00, Byte 8 wechselt 00/20).
// Gleiche ID gleichzeitig von zwei Sendern = Bitfehler; mit automatischer Wiederholung kollidieren beide immer
// wieder -> BUS-OFF (so im Log nach dem Schluessel-Start). Darum: Vorlage und Lebenszeichen vom DIM uebernehmen,
// direkt nach einem DIM-Frame senden und ohne automatische Wiederholung (single shot).
static uint8_t tmpl0B0[8] = {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x02, 0x00};
static uint32_t rx0B0Ms = 0, rx0B0Seq = 0, used0B0Seq = 0;
static uint8_t busOffs = 0;

static bool dimActive() { return rx0B0Ms && millis() - rx0B0Ms < 200; }

static twai_message_t makeHeaterFrame(uint8_t code, bool singleShot) {
  twai_message_t o = {};
  o.identifier = ID_HEATER_CMD; o.data_length_code = 8;
  memcpy(o.data, tmpl0B0, 8);
  o.data[2] = code;
  o.data[7] = tmpl0B0[7] ^ 0x20;   // naechstes Lebenszeichen nach dem letzten DIM-Frame
  o.ss = singleShot ? 1 : 0;
  return o;
}

static twai_message_t make06C(uint8_t b4) {
  twai_message_t o = {};
  o.identifier = ID_BLINK; o.data_length_code = 8;
  memcpy(o.data, tmpl06C, 8);
  o.data[3] = b4;
  o.data[7] = (blinkAlive ^= 0x20);
  o.ss = 1;   // keine automatische Wiederholung: kollidiert nicht dauerhaft mit dem 06C des CEM
  return o;
}

void canBlink(int n, uint16_t onMs, uint16_t offMs) { blinkReqOn = onMs; blinkReqOff = offMs; blinkReq = n; }

void canHeater(bool on, CmdSource src) {
  heaterReqSrc = src;
  heaterReq = on ? 1 : 2;
}

bool heaterRunningGuess(const char **why) {
  uint32_t now = millis();
  const char *w;
  bool r;
  // Kurz nach einem eigenen Befehl zaehlt der Befehl (470 braucht eine Weile bzw. zeigt im Nachlauf noch "laeuft")
  if (hi.lastCmd && now - hi.lastCmdMs < HEATER_OWN_CMD_MS) { r = hi.lastCmd == 1; w = "eigener letzter Befehl"; }
  else if (hi.st470Ms && now - hi.st470Ms < 10000) { r = is470Running(hi.st470); w = "Status 470"; }
  else { r = false; w = "Status unbekannt"; }
  if (why) *why = w;
  return r;
}

// Ein Druck auf die Lampentaste. Zwei Drucke in LAMP_DOUBLE_MS = Heizung umschalten.
static void lampPress() {
  uint32_t now = millis();
  if (!(lampFirstMs && now - lampFirstMs <= LAMP_DOUBLE_MS)) {
    lampFirstMs = now;
    evlog("Lampentaste 1x");
    return;
  }
  lampFirstMs = 0;
  if (!settings.lampTrigger) { evlog("Lampentaste 2x - Ausloesen ist abgeschaltet"); return; }
  const char *why;
  bool running = heaterRunningGuess(&why);
  if (running) {
    evlog("Lampentaste 2x -> STOPP (%s, 470=%02X)", why, hi.st470);
    canBlink(BLINK_STOP_N, BLINK_STOP_ON, BLINK_STOP_OFF);
    canHeater(false, SRC_LAMP);
  } else if (!powerStartAllowed()) {
    evlog("Lampentaste 2x -> START abgelehnt: Batterie %.2f V < %.2f V", powerVbat(), settings.vMinStart);
    snprintf(hi.result, sizeof(hi.result), "Start abgelehnt (Batterie %.1f V)", powerVbat());
    canBlink(BLINK_REFUSE_N, BLINK_REFUSE_ON, BLINK_REFUSE_OFF);
  } else {
    evlog("Lampentaste 2x -> START (%s, 470=%02X)", why, hi.st470);
    canBlink(BLINK_START_N, BLINK_START_ON, BLINK_START_OFF);
    canHeater(true, SRC_LAMP);
  }
}

static void onFrame(const twai_message_t &m) {
  uint32_t now = millis();
  hi.rxTotal++;
  hi.lastRxMs = now;
  if (!hi.busAwake) { hi.busAwake = true; hi.busWakeMs = now; Serial.printf("Bus wach (erste ID %03lX)\n", (unsigned long)m.identifier); }
  if (m.extd || m.rtr || m.data_length_code < 8) return;
  switch (m.identifier) {
    case ID_HEATER_STAT: {
      uint8_t v = m.data[6];
      if (hi.st470 == 0xFF || heat470(v) != heat470(hi.st470))
        evlog("Heizung meldet 470 = %02X (%s)", v, is470Off(v) ? "aus" : heat470(v) == 0x09 ? "startet" : is470Running(v) ? "laeuft" : "?");
      hi.st470 = v; hi.st470Ms = now;
      // eigener Lauf beendet (Heizung selbst abgeschaltet, Timer im Auto, ...)
      if (is470Off(v) && hi.ownRun && now - hi.lastCmdMs > HEATER_OWN_CMD_MS) hi.ownRun = false;
      break;
    }
    case ID_HEATER_CMD:
      memcpy(tmpl0B0, m.data, 8); tmpl0B0[2] = 0x00;
      rx0B0Ms = now; rx0B0Seq++;
      break;
    case ID_BLINK:
      // Vorlage nur aus fremden Frames (eigene sehen wir nicht), Byte 4 auf Ruhewert
      memcpy(tmpl06C, m.data, 8); tmpl06C[3] = 0x08;
      break;
    case ID_KEY: {
      uint8_t d = m.data[1];
      if (d != prev180 && (d == 0x36 || d == 0x24)) lampPress();
      prev180 = d;
      break;
    }
  }
}

static void heaterTick() {
  if (heaterReq) {
    int req = heaterReq; heaterReq = 0;
    uint8_t src = heaterReqSrc;
    uint32_t now = millis();
    heaterCode = req == 1 ? 0x03 : 0x02;
    hi.lastCmd = req; hi.lastCmdMs = now;
    if (req == 1) { hi.ownRun = true; hi.ownRunStartMs = now; } else hi.ownRun = false;
    heaterLeft = HEATER_REPEAT;
    heaterNext = now;
    watchUntil = 0;
    retriesLeft = req == 1 ? START_RETRIES : 0;
    retryAt = 0;
    heaterReadyWait = true; readyWaitSince = now; busOffs = 0;
    snprintf(hi.result, sizeof(hi.result), "%s gesendet (%s)", req == 1 ? "Start" : "Stopp", srcName(src));
    evlog("HEIZUNG %s (Quelle: %s)", req == 1 ? "START" : "STOPP", srcName(src));
    ensureNormal();
    if (!hi.busAwake) {
      // Bus schlaeft: erster Frame weckt die Steuergeraete (Controller wiederholt ihn bis zur Quittung)
      evlog("Bus schlaeft - wecke ihn");
      tx(makeHeaterFrame(heaterCode, false), 20);
      heaterWakeUntil = now + BUS_WAKE_TIMEOUT_MS;
    }
  }
  if (heaterWakeUntil) {
    if (hi.busAwake) { heaterWakeUntil = 0; heaterNext = millis() + HEATER_WAKE_SETTLE_MS; heaterReadyWait = true; }
    else if (after(heaterWakeUntil)) {
      evlog("Bus ist nicht aufgewacht - Abbruch");
      snprintf(hi.result, sizeof(hi.result), "Fehler: Bus nicht aufgewacht");
      heaterWakeUntil = 0; heaterLeft = 0;
    }
  }
  if (!heaterWakeUntil && heaterLeft > 0 && heaterReadyWait) {
    // Erst senden, wenn das Heizungs-Steuergeraet nach dem Buswecken bereit ist
    uint32_t now = millis(), awake = now - hi.busWakeMs;
    bool seen470 = hi.st470Ms && (int32_t)(hi.st470Ms - hi.busWakeMs) >= 0;
    bool ready = awake >= HEATER_READY_MIN_MS && seen470 && now - hi.st470Ms < 2000;
    // Erst nach dem Blinken senden: 06C und 0B0 gleichzeitig haben im Test den Bus ueberlastet (BUS-OFF)
    bool blinkHold = canBlinking() && now - readyWaitSince < 10000;
    if (!blinkHold && (ready || awake >= HEATER_READY_MAX_MS)) {
      heaterReadyWait = false;
      if (now - readyWaitSince > 100)   // nur loggen, wenn wirklich gewartet wurde
        evlog("Heizung bereit nach %lu ms Buswachzeit%s", (unsigned long)awake, seen470 ? "" : " (keine 470 gesehen)");
      uint32_t t = now + (seen470 ? HEATER_READY_GAP_MS : 0);
      if ((int32_t)(t - heaterNext) > 0) heaterNext = t;
    }
  }
  if (!heaterWakeUntil && !heaterReadyWait && heaterLeft > 0 && after(heaterNext)
      && (!dimActive() || (rx0B0Seq != used0B0Seq && millis() - rx0B0Ms < 15))) {
    used0B0Seq = rx0B0Seq;   // DIM sendet 0B0: genau einmal direkt nach jedem DIM-Frame senden
    if (heaterLeft == HEATER_REPEAT && retriesLeft == START_RETRIES && heaterCode == 0x03)
      evlog("Start-Paket 1 (470=%02X, Bus %lu ms wach)", hi.st470, (unsigned long)(millis() - hi.busWakeMs));
    tx(makeHeaterFrame(heaterCode, true), 20);
    heaterNext = millis() + (dimActive() ? 20 : HEATER_INTERVAL_MS);
    if (--heaterLeft == 0) {
      watchStart = heaterCode == 0x03;
      watchUntil = millis() + (watchStart ? FEEDBACK_START_MS : FEEDBACK_STOP_MS);
      retryAt = (watchStart && retriesLeft) ? millis() + (retriesLeft == START_RETRIES ? START_REPEAT_MS : START_RETRY_MS) : 0;
    }
  }
  if (watchUntil && retryAt && after(retryAt) && !is470Running(hi.st470)) {
    // Heizung hat nicht reagiert -> Startbefehl einmal wiederholen
    retriesLeft--; retryAt = 0; watchUntil = 0;
    evlog("Start-Paket %d (470=%02X, Bus %lu ms wach)", START_RETRIES - retriesLeft + 1, hi.st470, (unsigned long)(millis() - hi.busWakeMs));
    heaterLeft = HEATER_REPEAT; heaterNext = millis();
    ensureNormal();
    if (!hi.busAwake) { tx(makeHeaterFrame(heaterCode, false), 20); heaterWakeUntil = millis() + BUS_WAKE_TIMEOUT_MS; }
  }
  if (watchUntil) {
    bool ok = watchStart ? is470Running(hi.st470) : is470Off(hi.st470);
    if (ok) {
      snprintf(hi.result, sizeof(hi.result), "%s bestaetigt (470=%02X)", watchStart ? "Start" : "Stopp", hi.st470);
      evlog("%s", hi.result);
      watchUntil = 0; retryAt = 0;
    } else if (after(watchUntil)) {
      retryAt = 0;
      if (watchStart) {
        snprintf(hi.result, sizeof(hi.result), "Start NICHT bestaetigt (470=%02X)", hi.st470);
        hi.ownRun = false;   // Heizung laeuft nicht -> Laufzeitgrenze nicht scharf schalten
        hi.lastCmd = 0;      // naechster Doppeldruck richtet sich nach 470 (also wieder Start)
      }
      else snprintf(hi.result, sizeof(hi.result), "Stopp gesendet, 470 noch %02X", hi.st470);
      evlog("%s", hi.result);
      watchUntil = 0;
    }
  }
}

static void blinkTick() {
  if (blinkReq) {
    int n = blinkReq; blinkReq = 0;
    busOffs = 0;
    ensureNormal();
    blinkOnMs = blinkReqOn; blinkOffMs = blinkReqOff;
    if (n > 0) { blinkPhases = n * 2; blinkOn = true; } else { blinkPhases = 0; blinkOn = false; }
    blinkTail = BLINK_TAIL_88 + BLINK_TAIL_08;
    blinkTailDeadline = 0;
    blinkGuard = BLINK_GUARD_MAGIC;
    if (!hi.busAwake && n > 0) {
      // erst wecken (Ruhewert 08 schaltet nichts ein), sonst gehen Frames verloren
      { twai_message_t w = make06C(0x08); w.ss = 0; tx(w, 20); }   // Weck-Frame muss wiederholt werden duerfen
      blinkWakeUntil = millis() + BUS_WAKE_TIMEOUT_MS;
    } else {
      blinkWakeUntil = 0;
      blinkNext = millis(); blinkPhaseEnd = millis() + blinkOnMs;
    }
  }
  if (blinkWakeUntil) {
    if (hi.busAwake) {
      blinkWakeUntil = 0;
      blinkNext = millis() + BLINK_WAKE_SETTLE_MS;
      blinkPhaseEnd = blinkNext + blinkOnMs;
    } else if (after(blinkWakeUntil)) {
      evlog("Blinker: Bus nicht aufgewacht - Abbruch");
      blinkWakeUntil = 0; blinkPhases = 0; blinkTail = 0; blinkGuard = 0;
    }
  }
  if (blinkWakeUntil || (blinkPhases <= 0 && blinkTail <= 0) || !after(blinkNext)) return;
  if (blinkPhases > 0 && after(blinkPhaseEnd)) {
    blinkPhases--; blinkOn = !blinkOn;
    if (blinkPhases > 0) blinkPhaseEnd = millis() + (blinkOn ? blinkOnMs : blinkOffMs);
  }
  bool on = blinkPhases > 0 && blinkOn;
  // wie das CEM: an = E8, dann 88 (schaltet sofort ab), zum Schluss 08 (Ruhewert)
  uint8_t b4 = on ? 0xE8 : (blinkPhases > 0 || blinkTail > BLINK_TAIL_08) ? 0x88 : 0x08;
  bool sent = tx(make06C(b4), 10);
  if (blinkPhases == 0) {
    if (!blinkTailDeadline) blinkTailDeadline = millis() + BLINK_TAIL_TIMEOUT_MS;
    if (sent && hi.busAwake) blinkTail--;   // nur Frames zaehlen, die bei wachem Bus raus sind
    if (blinkTail <= 0 || after(blinkTailDeadline)) {
      if (blinkTail > 0) evlog("Blinker: Aus-Sequenz nur teilweise gesendet (%d fehlen)", blinkTail);
      blinkTail = 0; blinkGuard = 0;
    }
  }
  blinkNext = millis() + 20;
}

bool canBlinking() { return blinkReq || blinkWakeUntil || blinkPhases > 0 || blinkTail > 0; }

bool canBusy() {
  return heaterReq || heaterLeft > 0 || heaterWakeUntil || retryAt || canBlinking();
}

void canLoop() {
  uint32_t now = millis();
  if (!installed) {
    if (now - lastInstallTry > 2000) { lastInstallTry = now; startDriver(false); }
    if (!installed) { delay(5); return; }
  }

  twai_message_t m;
  int n = 0;
  while (n < 32 && twai_receive(&m, n == 0 ? pdMS_TO_TICKS(5) : 0) == ESP_OK) { onFrame(m); n++; }

  heaterTick();
  blinkTick();

  // nach dem Senden wieder still mithoeren
  if (autoNormal && !canBusy()) { autoNormal = false; startDriver(false); }

  now = millis();
  if (hi.busAwake && now - hi.lastRxMs > BUS_QUIET_MS) {
    hi.busAwake = false; prev180 = 0xFF; lampFirstMs = 0;
    Serial.println("Bus ruhig (schlaeft)");
  }
  if (now - lastStatusCheck > 500) {
    lastStatusCheck = now;
    twai_status_info_t s;
    if (installed && twai_get_status_info(&s) == ESP_OK && s.state == TWAI_STATE_BUS_OFF) {
      bool active = heaterLeft > 0 || heaterWakeUntil || heaterReadyWait || retryAt || canBlinking();
      busOffs++;
      if (active && busOffs <= 3) {
        // Sequenz laeuft noch: Controller neu starten und weitermachen
        evlog("CAN: BUS-OFF (%u) - Neustart, Sequenz laeuft weiter", busOffs);
        startDriver(true); autoNormal = true;
      } else {
        evlog("CAN: BUS-OFF - Abbruch, Neustart im Listen-Only-Modus");
        heaterLeft = 0; heaterWakeUntil = 0; heaterReadyWait = false; retryAt = 0; blinkPhases = 0;   // Aus-Sequenz (blinkTail) bleibt bestehen
        autoNormal = false;
        startDriver(false);
        if (blinkTail > 0) { ensureNormal(); }
      }
    }
  }
}

void canBegin() {
#if PIN_CAN_RS >= 0
  gpio_reset_pin((gpio_num_t)PIN_CAN_RS);
#endif
  startDriver(false);
  if (blinkGuard == BLINK_GUARD_MAGIC) {
    evlog("Neustart waehrend Blinken erkannt - sende Aus-Sequenz");
    blinkReq = -1;
  }
}

void canSuspend() {
  stopDriver();
  gpio_set_level((gpio_num_t)PIN_CAN_TX, 1);
  gpio_set_direction((gpio_num_t)PIN_CAN_TX, GPIO_MODE_OUTPUT);
  gpio_hold_en((gpio_num_t)PIN_CAN_TX);                 // TX bleibt im Schlaf sicher High
  gpio_set_direction((gpio_num_t)PIN_CAN_RX, GPIO_MODE_INPUT);
  rsStandby(true);                                      // Transceiver-Standby (falls verdrahtet), Empfaenger bleibt aktiv
  hi.busAwake = false; prev180 = 0xFF; lampFirstMs = 0;
}

void canResume() {
  startDriver(false);   // gibt TX frei und holt den Transceiver aus dem Standby
}
