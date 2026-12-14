// CAN via the internal controller (TWAI) + SN65HVD230.
// Normally in listen-only mode (sends/acknowledges nothing), normal mode only briefly for sending.
#include "can_ctrl.h"
#include "config.h"
#include "settings.h"
#include "evlog.h"
#include "power.h"
#include "busmon.h"
#include "plog.h"
#include <driver/twai.h>
#include <driver/gpio.h>
#include <esp_attr.h>

HeaterInfo hi;

// Survives a reset (not a power loss): was an indicator on at the time of the reset?
#define BLINK_GUARD_MAGIC 0xB11AC06CUL
static RTC_NOINIT_ATTR uint32_t blinkGuard;

static bool installed = false, normalMode = false, autoNormal = false;
static uint32_t lastInstallTry = 0, lastStatusCheck = 0;

// Heater
static volatile int heaterReq = 0;            // 1 = start, 2 = stop
static volatile uint8_t heaterReqSrc = 0;
static int heaterLeft = 0;
static uint8_t heaterCode = 0;
static uint32_t heaterNext = 0, heaterWakeUntil = 0;
static uint32_t watchUntil = 0;
static bool heaterReadyWait = false;   // wait until the heater ECU is ready
static uint32_t retryAt = 0;          // time of the next start repetition (0 = none)
static uint8_t retriesLeft = 0;
static uint32_t readyWaitSince = 0;
static bool watchStart = false;

// Lamp button
static uint8_t prev180 = 0xFF;
static uint32_t lampFirstMs = 0;

// start aborted by the heater shortly after our start -> start again (see EARLY_ABORT_MS)
static uint8_t earlyRetries = 0;
static uint32_t earlyRetryAt = 0;   // time of the next start after an aborted start (0 = none)
static const uint16_t earlyPauses[] = EARLY_RETRY_PAUSES;
static uint32_t dimStopMs = 0;   // DIM (instrument cluster menu) sent a stop request
static uint32_t dimStartMs = 0;

// Indicators
static uint8_t tmpl06C[8] = {0x00, 0x38, 0x1C, 0x08, 0x31, 0xB5, 0x2F, 0x20};
static volatile int blinkReq = 0;
static volatile uint16_t blinkReqOn = BLINK_START_ON, blinkReqOff = BLINK_START_OFF;
static uint16_t blinkOnMs = 0, blinkOffMs = 0;
static int blinkPhases = 0, blinkTail = 0;
static uint32_t blinkTailDeadline = 0, blinkWakeUntil = 0, blinkPhaseEnd = 0, blinkNext = 0;
static bool blinkOn = false;
static uint8_t blinkAlive = 0;

static const char *srcName(uint8_t s) {
  return s == SRC_LAMP ? L("Schluessel", "key") : s == SRC_WEB ? "Web" : s == SRC_LIMIT ? L("Laufzeitgrenze", "run-time limit") : s == SRC_RETRY ? L("Wiederholung nach Startabbruch", "retry after aborted start") : L("Unterspannung", "undervoltage");
}

// 470 byte 7 is a bit field: the upper bits (e.g. 0x40) mean something else, the heater state is in the low nibble.
// 08 = off, 09 = starting, 0A/0D = running (observed; 48 = 08 + bit 6)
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
  // Force TX to "recessive" (high) before uninstalling so the transceiver never drives dominant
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
    evlog(L("CAN: Start fehlgeschlagen (%d)", "CAN: start failed (%d)"), (int)e);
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
  if (ok) busmonFrame(m.identifier, m.extd, m.data_length_code, m.data, true);
  return ok;
}

// While the car is awake, 0B0 is also sent cyclically by the instrument cluster (DIM) (byte 3 = 00, byte 8 alternates 00/20).
// The same ID from two senders at the same time = bit error; with automatic retransmission both collide again and
// again -> BUS-OFF (seen in the log after a key start). Therefore: copy template and alive counter from the DIM,
// send right after a DIM frame and without automatic retransmission (single shot).
static uint8_t tmpl0B0[8] = {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x02, 0x00};
static uint32_t rx0B0Ms = 0, rx0B0Seq = 0, used0B0Seq = 0;
static uint8_t busOffs = 0;

static bool dimActive() { return rx0B0Ms && millis() - rx0B0Ms < 200; }

static twai_message_t makeHeaterFrame(uint8_t code, bool singleShot) {
  twai_message_t o = {};
  o.identifier = ID_HEATER_CMD; o.data_length_code = 8;
  memcpy(o.data, tmpl0B0, 8);
  o.data[2] = code;
  o.data[7] = tmpl0B0[7] ^ 0x20;   // next alive value after the last DIM frame
  o.ss = singleShot ? 1 : 0;
  return o;
}

static twai_message_t make06C(uint8_t b4) {
  twai_message_t o = {};
  o.identifier = ID_BLINK; o.data_length_code = 8;
  memcpy(o.data, tmpl06C, 8);
  o.data[3] = b4;
  o.data[7] = (blinkAlive ^= 0x20);
  o.ss = 1;   // no automatic retransmission: avoids repeated collisions with the CEM's 06C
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
  // Shortly after our own command, the command wins (470 takes a while, or still shows "running" during the after-run)
  if (hi.lastCmd && now - hi.lastCmdMs < HEATER_OWN_CMD_MS) { r = hi.lastCmd == 1; w = L("eigener letzter Befehl", "own last command"); }
  else if (hi.st470Ms && now - hi.st470Ms < 10000) { r = is470Running(hi.st470); w = L("Status 470", "status 470"); }
  else if (hi.st470Ms && now - hi.st470Ms < STAT470_VALID_MS) { r = is470Running(hi.st470); w = L("letzter Status 470", "last status 470"); }
  else { r = false; w = L("Status unbekannt", "status unknown"); }
  if (why) *why = w;
  return r;
}

// One press of the lamp button. Two presses within LAMP_DOUBLE_MS = toggle the heater.
static void lampPress() {
  uint32_t now = millis();
  if (!(lampFirstMs && now - lampFirstMs <= LAMP_DOUBLE_MS)) {
    lampFirstMs = now;
    evlog(L("Lampentaste 1x", "Lamp button 1x"));
    recTrigger(L("Lampentaste 1x", "lamp button 1x"));
    return;
  }
  lampFirstMs = 0;
  if (!settings.lampTrigger) { evlog(L("Lampentaste 2x - Ausloesen ist abgeschaltet", "Lamp button 2x - trigger is disabled")); return; }
  const char *why;
  bool running = heaterRunningGuess(&why);
  if (running) {
    evlog(L("Lampentaste 2x -> STOPP (%s, 470=%02X)", "Lamp button 2x -> STOP (%s, 470=%02X)"), why, hi.st470);
    canBlink(BLINK_STOP_N, BLINK_STOP_ON, BLINK_STOP_OFF);
    canHeater(false, SRC_LAMP);
  } else if (!powerStartAllowed()) {
    evlog(L("Lampentaste 2x -> START abgelehnt: Batterie %.2f V < %.2f V", "Lamp button 2x -> START refused: battery %.2f V < %.2f V"), powerVbat(), settings.vMinStart);
    snprintf(hi.result, sizeof(hi.result), L("Start abgelehnt (Batterie %.1f V)", "Start refused (battery %.1f V)"), powerVbat());
    canBlink(BLINK_REFUSE_N, BLINK_REFUSE_ON, BLINK_REFUSE_OFF);
  } else {
    evlog(L("Lampentaste 2x -> START (%s, 470=%02X)", "Lamp button 2x -> START (%s, 470=%02X)"), why, hi.st470);
    canBlink(BLINK_START_N, BLINK_START_ON, BLINK_START_OFF);
    canHeater(true, SRC_LAMP);
  }
}

static void onFrame(const twai_message_t &m) {
  uint32_t now = millis();
  hi.rxTotal++;
  if (!hi.busAwake) hi.busSleptMs = hi.lastRxMs ? now - hi.lastRxMs : 0;
  hi.lastRxMs = now;
  if (!hi.busAwake) { hi.busAwake = true; hi.busWakeMs = now; busmonBusState(true); Serial.printf("Bus awake (first ID %03lX)\n", (unsigned long)m.identifier); }
  busmonFrame(m.identifier, m.extd, m.data_length_code, m.data, false);
  if (m.extd || m.rtr || m.data_length_code < 8) return;
  switch (m.identifier) {
    case ID_HEATER_STAT: {
      uint8_t v = m.data[6];
      if (hi.st470 == 0xFF || heat470(v) != heat470(hi.st470))
        evlog(L("Heizung meldet 470 = %02X (%s)", "Heater reports 470 = %02X (%s)"), v, is470Off(v) ? L("aus", "off") : heat470(v) == 0x09 ? L("startet", "starting") : is470Running(v) ? L("laeuft", "running") : "?");
      hi.st470 = v; hi.st470Ms = now;
      if (hi.lastCmd == 1 && is470Running(v)) hi.seenRun = true;
      // The heater switched itself off after our start (aborted, its own run time, fault, ...):
      // end our run immediately, otherwise the run-time limit would later send a pointless stop and
      // the toggle logic would still assume "running".
      if (is470Off(v) && hi.lastCmd == 1 && hi.seenRun) {
        bool dimStop = dimStopMs && now - dimStopMs < 5000;
        evlog(L("Heizung hat sich selbst abgeschaltet (470=%02X, nach %lu s)%s", "Heater switched itself off (470=%02X, after %lu s)%s"),
              v, (unsigned long)((now - hi.lastCmdMs) / 1000), dimStop ? L(" - Stopp kam vom Tacho-Menue", " - stop came from the cluster menu") : "");
        snprintf(hi.result, sizeof(hi.result), L("Heizung selbst aus nach %lu s", "Heater off by itself after %lu s"),
                 (unsigned long)((now - hi.lastCmdMs) / 1000));
        recTrigger(L("Heizung selbst aus", "heater off by itself"));
        // Observed in testing: after a key start the heater sometimes went 79 -> 08 within a second
        // (start aborted) although the next start a minute later ran fine. Then simply start again.
        // Observed after ~10 h standstill: the first 1-3 starts were aborted, a start a few seconds later ran.
        // So: start again with growing pauses (3, 6, 10, 15 s).
        if (now - hi.lastCmdMs < EARLY_ABORT_MS && !dimStop && earlyRetries < EARLY_RETRIES) {
          uint16_t pause = earlyPauses[earlyRetries < sizeof(earlyPauses) / sizeof(earlyPauses[0]) ? earlyRetries : sizeof(earlyPauses) / sizeof(earlyPauses[0]) - 1];
          earlyRetries++;
          evlog(L("Startabbruch erkannt - neuer Versuch %u/%u in %u s", "Start aborted - new attempt %u/%u in %u s"), earlyRetries, (unsigned)EARLY_RETRIES, pause / 1000);
          earlyRetryAt = now + pause;
          if (!earlyRetryAt) earlyRetryAt = 1;
        } else if (now - hi.lastCmdMs < EARLY_ABORT_MS && !dimStop) {
          evlog(L("Start %u x abgebrochen - gebe auf", "Start aborted %u times - giving up"), (unsigned)EARLY_RETRIES + 1);
          snprintf(hi.result, sizeof(hi.result), "%s", L("Start mehrfach abgebrochen", "Start aborted repeatedly"));
        }
        hi.ownRun = false; hi.lastCmd = 0; hi.seenRun = false;
      }
      // our own run has ended (heater switched off by itself, car timer, ...)
      if (is470Off(v) && hi.ownRun && now - hi.lastCmdMs > HEATER_OWN_CMD_MS) hi.ownRun = false;
      break;
    }
    case ID_HEATER_CMD:
      if (m.data[2] == 0x02 && now - dimStopMs > 3000) {
        // somebody else (DIM menu) requests "stop"
        evlog(L("Tacho/DIM sendet STOPP (0B0)", "Cluster/DIM sends STOP (0B0)"));
        earlyRetryAt = 0;
        recTrigger(L("Stopp vom Tacho", "stop from cluster"));
        dimStopMs = now;
      } else if (m.data[2] == 0x02) dimStopMs = now;
      if (m.data[2] == 0x03 && now - dimStartMs > 3000) {
        evlog(L("Tacho/DIM sendet START (0B0)", "Cluster/DIM sends START (0B0)"));
        recTrigger(L("Start vom Tacho", "start from cluster"));
        dimStartMs = now;
      } else if (m.data[2] == 0x03) dimStartMs = now;
      memcpy(tmpl0B0, m.data, 8); tmpl0B0[2] = 0x00;
      rx0B0Ms = now; rx0B0Seq++;
      break;
    case ID_BLINK:
      // template only from other nodes' frames (we do not see our own), byte 4 set to idle value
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
  if (earlyRetryAt && !heaterReq && (int32_t)(millis() - earlyRetryAt) >= 0) { earlyRetryAt = 0; heaterReq = 1; heaterReqSrc = SRC_RETRY; }
  if (heaterReq) {
    int req = heaterReq; heaterReq = 0;
    uint8_t src = heaterReqSrc;
    uint32_t now = millis();
    heaterCode = req == 1 ? 0x03 : 0x02;
    hi.lastCmd = req; hi.lastCmdMs = now; hi.seenRun = false;
    if (req == 1) { hi.ownRun = true; hi.ownRunStartMs = now; } else hi.ownRun = false;
    heaterLeft = HEATER_REPEAT;
    heaterNext = now;
    watchUntil = 0;
    retriesLeft = req == 1 ? START_RETRIES : 0;
    retryAt = 0;
    heaterReadyWait = true; readyWaitSince = now; busOffs = 0;
    snprintf(hi.result, sizeof(hi.result), L("%s gesendet (%s)", "%s sent (%s)"), req == 1 ? "Start" : L("Stopp", "Stop"), srcName(src));
    evlog(L("HEIZUNG %s (Quelle: %s)", "HEATER %s (source: %s)"), req == 1 ? "START" : L("STOPP", "STOP"), srcName(src));
    if (src != SRC_RETRY) { earlyRetries = 0; earlyRetryAt = 0; }   // new command from the user: retry budget again, pending retry cancelled
    recTrigger(req == 1 ? "START" : L("STOPP", "STOP"));
    ensureNormal();
    if (!hi.busAwake) {
      // Bus asleep: the first frame wakes the ECUs (the controller repeats it until it is acknowledged)
      evlog(L("Bus schlaeft - wecke ihn", "Bus asleep - waking it"));
      tx(makeHeaterFrame(heaterCode, false), 20);
      heaterWakeUntil = now + BUS_WAKE_TIMEOUT_MS;
    }
  }
  if (heaterWakeUntil) {
    if (hi.busAwake) { heaterWakeUntil = 0; heaterNext = millis() + HEATER_WAKE_SETTLE_MS; heaterReadyWait = true; }
    else if (after(heaterWakeUntil)) {
      evlog(L("Bus ist nicht aufgewacht - Abbruch", "Bus did not wake up - aborted"));
      snprintf(hi.result, sizeof(hi.result), "%s", L("Fehler: Bus nicht aufgewacht", "Error: bus did not wake up"));
      heaterWakeUntil = 0; heaterLeft = 0;
    }
  }
  if (!heaterWakeUntil && heaterLeft > 0 && heaterReadyWait) {
    // Only send once the heater ECU is ready after the bus wake-up
    uint32_t now = millis(), awake = now - hi.busWakeMs;
    bool seen470 = hi.st470Ms && (int32_t)(hi.st470Ms - hi.busWakeMs) >= 0;
    // after a long standstill the ECUs need longer (observed: first starts aborted) -> wait longer
    bool longSleep = hi.busSleptMs > LONG_SLEEP_MS && heaterCode == 0x03;
    uint32_t minMs = longSleep ? HEATER_READY_LONG_MS : HEATER_READY_MIN_MS;
    uint32_t maxMs = longSleep ? HEATER_READY_LONG_MS + 2000 : HEATER_READY_MAX_MS;
    static uint32_t loggedWake = 0;
    if (longSleep && loggedWake != hi.busWakeMs) {
      loggedWake = hi.busWakeMs;
      evlog(L("Lange Standzeit (Bus %lu min aus) - warte %u s vor dem Start", "Long standstill (bus off for %lu min) - waiting %u s before starting"),
            (unsigned long)(hi.busSleptMs / 60000), (unsigned)(HEATER_READY_LONG_MS / 1000));
    }
    bool ready = awake >= minMs && seen470 && now - hi.st470Ms < 2000;
    // Only send after blinking: 06C and 0B0 at the same time overloaded the bus in testing (BUS-OFF)
    bool blinkHold = canBlinking() && now - readyWaitSince < 10000;
    if (!blinkHold && (ready || awake >= maxMs)) {
      heaterReadyWait = false;
      if (now - readyWaitSince > 100)   // only log if we actually waited
        evlog(L("Heizung bereit nach %lu ms Buswachzeit%s", "Heater ready after %lu ms bus awake time%s"), (unsigned long)awake, seen470 ? "" : L(" (keine 470 gesehen)", " (no 470 seen)"));
      uint32_t t = now + (seen470 ? HEATER_READY_GAP_MS : 0);
      if ((int32_t)(t - heaterNext) > 0) heaterNext = t;
    }
  }
  if (!heaterWakeUntil && !heaterReadyWait && heaterLeft > 0 && after(heaterNext)
      && (!dimActive() || (rx0B0Seq != used0B0Seq && millis() - rx0B0Ms < 15))) {
    used0B0Seq = rx0B0Seq;   // DIM is sending 0B0: send exactly once right after each DIM frame
    if (heaterLeft == HEATER_REPEAT && retriesLeft == START_RETRIES && heaterCode == 0x03)
      evlog(L("Start-Paket 1 (470=%02X, Bus %lu ms wach)", "Start packet 1 (470=%02X, bus awake %lu ms)"), hi.st470, (unsigned long)(millis() - hi.busWakeMs));
    tx(makeHeaterFrame(heaterCode, true), 20);
    heaterNext = millis() + (dimActive() ? 20 : HEATER_INTERVAL_MS);
    if (--heaterLeft == 0) {
      watchStart = heaterCode == 0x03;
      watchUntil = millis() + (watchStart ? FEEDBACK_START_MS : FEEDBACK_STOP_MS);
      retryAt = (watchStart && retriesLeft) ? millis() + (retriesLeft == START_RETRIES ? START_REPEAT_MS : START_RETRY_MS) : 0;
    }
  }
  if (watchUntil && retryAt && after(retryAt) && !is470Running(hi.st470)) {
    // heater has not reacted -> repeat the start command
    retriesLeft--; retryAt = 0; watchUntil = 0;
    evlog(L("Start-Paket %d (470=%02X, Bus %lu ms wach)", "Start packet %d (470=%02X, bus awake %lu ms)"), START_RETRIES - retriesLeft + 1, hi.st470, (unsigned long)(millis() - hi.busWakeMs));
    heaterLeft = HEATER_REPEAT; heaterNext = millis();
    ensureNormal();
    if (!hi.busAwake) { tx(makeHeaterFrame(heaterCode, false), 20); heaterWakeUntil = millis() + BUS_WAKE_TIMEOUT_MS; }
  }
  if (watchUntil) {
    bool ok = watchStart ? is470Running(hi.st470) : is470Off(hi.st470);
    if (ok) {
      snprintf(hi.result, sizeof(hi.result), L("%s bestaetigt (470=%02X)", "%s confirmed (470=%02X)"), watchStart ? "Start" : L("Stopp", "Stop"), hi.st470);
      evlog("%s", hi.result);
      watchUntil = 0; retryAt = 0;
    } else if (after(watchUntil)) {
      retryAt = 0;
      if (watchStart) {
        snprintf(hi.result, sizeof(hi.result), L("Start NICHT bestaetigt (470=%02X)", "Start NOT confirmed (470=%02X)"), hi.st470);
        recTrigger(L("Start nicht bestaetigt", "start not confirmed"));
        hi.ownRun = false;   // heater not running -> do not arm the run-time limit
        hi.lastCmd = 0;      // next double press follows 470 (i.e. start again)
      }
      else snprintf(hi.result, sizeof(hi.result), L("Stopp gesendet, 470 noch %02X", "Stop sent, 470 still %02X"), hi.st470);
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
      // wake first (idle value 08 switches nothing on), otherwise frames get lost
      { twai_message_t w = make06C(0x08); w.ss = 0; tx(w, 20); }   // the wake frame must be allowed to repeat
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
      evlog(L("Blinker: Bus nicht aufgewacht - Abbruch", "Indicators: bus did not wake up - aborted"));
      blinkWakeUntil = 0; blinkPhases = 0; blinkTail = 0; blinkGuard = 0;
    }
  }
  if (blinkWakeUntil || (blinkPhases <= 0 && blinkTail <= 0) || !after(blinkNext)) return;
  if (blinkPhases > 0 && after(blinkPhaseEnd)) {
    blinkPhases--; blinkOn = !blinkOn;
    if (blinkPhases > 0) blinkPhaseEnd = millis() + (blinkOn ? blinkOnMs : blinkOffMs);
  }
  bool on = blinkPhases > 0 && blinkOn;
  // like the CEM: on = E8, then 88 (switches off immediately), finally 08 (idle value)
  uint8_t b4 = on ? 0xE8 : (blinkPhases > 0 || blinkTail > BLINK_TAIL_08) ? 0x88 : 0x08;
  bool sent = tx(make06C(b4), 10);
  if (blinkPhases == 0) {
    if (!blinkTailDeadline) blinkTailDeadline = millis() + BLINK_TAIL_TIMEOUT_MS;
    if (sent && hi.busAwake) blinkTail--;   // only count frames sent while the bus was awake
    if (blinkTail <= 0 || after(blinkTailDeadline)) {
      if (blinkTail > 0) evlog(L("Blinker: Aus-Sequenz nur teilweise gesendet (%d fehlen)", "Indicators: off sequence only partly sent (%d missing)"), blinkTail);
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

  // after sending, go back to listening silently
  if (autoNormal && !canBusy()) { autoNormal = false; startDriver(false); }

  now = millis();
  if (hi.busAwake && now - hi.lastRxMs > BUS_QUIET_MS) {
    hi.busAwake = false; prev180 = 0xFF; lampFirstMs = 0;
    busmonBusState(false);
    Serial.println("Bus quiet (asleep)");
  }
  if (now - lastStatusCheck > 500) {
    lastStatusCheck = now;
    twai_status_info_t s;
    if (installed && twai_get_status_info(&s) == ESP_OK && s.state == TWAI_STATE_BUS_OFF) {
      bool active = heaterLeft > 0 || heaterWakeUntil || heaterReadyWait || retryAt || canBlinking();
      busOffs++;
      recTrigger("BUS-OFF");
      if (active && busOffs <= 3) {
        // sequence still running: restart the controller and carry on
        evlog(L("CAN: BUS-OFF (%u) - Neustart, Sequenz laeuft weiter", "CAN: BUS-OFF (%u) - restart, sequence continues"), busOffs);
        startDriver(true); autoNormal = true;
      } else {
        evlog(L("CAN: BUS-OFF - Abbruch, Neustart im Listen-Only-Modus", "CAN: BUS-OFF - aborted, restart in listen-only mode"));
        heaterLeft = 0; heaterWakeUntil = 0; heaterReadyWait = false; retryAt = 0; blinkPhases = 0;   // the off sequence (blinkTail) is kept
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
    evlog(L("Neustart waehrend Blinken erkannt - sende Aus-Sequenz", "Reboot during blinking detected - sending off sequence"));
    blinkReq = -1;
  }
}

void canSuspend() {
  stopDriver();
  gpio_set_level((gpio_num_t)PIN_CAN_TX, 1);
  gpio_set_direction((gpio_num_t)PIN_CAN_TX, GPIO_MODE_OUTPUT);
  gpio_hold_en((gpio_num_t)PIN_CAN_TX);                 // TX stays safely high while sleeping
  gpio_set_direction((gpio_num_t)PIN_CAN_RX, GPIO_MODE_INPUT);
  rsStandby(true);                                      // transceiver standby (if wired), receiver stays active
  hi.busAwake = false; prev180 = 0xFF; lampFirstMs = 0;
}

void canResume() {
  startDriver(false);   // releases TX and takes the transceiver out of standby
}
