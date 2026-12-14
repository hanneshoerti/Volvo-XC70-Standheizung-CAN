#pragma once
#include <Arduino.h>

enum CmdSource : uint8_t { SRC_LAMP = 0, SRC_WEB = 1, SRC_LIMIT = 2, SRC_VOLT = 3, SRC_RETRY = 4 };

struct HeaterInfo {
  uint8_t  st470 = 0xFF;      // 470 byte 7, 0xFF = never seen
  uint32_t st470Ms = 0;
  uint8_t  lastCmd = 0;       // 1 = start, 2 = stop (our own last command)
  uint32_t lastCmdMs = 0;
  bool     ownRun = false;    // we started it and it is running (for the run-time limit)
  uint32_t ownRunStartMs = 0;
  bool     seenRun = false;    // heater reported starting/running since our last start
  bool     busAwake = false;
  uint32_t busWakeMs = 0;     // when the bus last woke up
  uint32_t busSleptMs = 0;    // how long the bus had been asleep before that
  uint32_t lastRxMs = 0;
  uint32_t rxTotal = 0, txTotal = 0, txFail = 0;
  bool     canOk = false;
  char     result[64] = "-";  // result of the last command
};
extern HeaterInfo hi;

void canBegin();
void canLoop();                         // called from loop(), blocks for max. ~5 ms
void canHeater(bool on, CmdSource src); // request start/stop (executed in canLoop)
void canBlink(int n, uint16_t onMs, uint16_t offMs);
bool canBusy();                         // is a transmit sequence running?
bool canBlinking();
bool heaterRunningGuess(const char **why = nullptr);  // toggle logic: is the heater running?
bool is470Running(uint8_t v);
bool is470Off(uint8_t v);
uint8_t heat470(uint8_t v);   // heater part (low nibble) of 470 byte 7
void canSuspend();                      // before sleeping: driver off, TX safely recessive
void canResume();                       // after waking up
