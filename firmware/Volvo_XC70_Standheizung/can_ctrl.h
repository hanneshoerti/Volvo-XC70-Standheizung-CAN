#pragma once
#include <Arduino.h>

enum CmdSource : uint8_t { SRC_LAMP = 0, SRC_WEB = 1, SRC_LIMIT = 2, SRC_VOLT = 3 };

struct HeaterInfo {
  uint8_t  st470 = 0xFF;      // 470 Byte 7, 0xFF = noch nie gesehen
  uint32_t st470Ms = 0;
  uint8_t  lastCmd = 0;       // 1 = Start, 2 = Stopp (eigener letzter Befehl)
  uint32_t lastCmdMs = 0;
  bool     ownRun = false;    // wir haben gestartet und es laeuft (fuer Laufzeitbegrenzung)
  uint32_t ownRunStartMs = 0;
  bool     busAwake = false;
  uint32_t busWakeMs = 0;     // wann der Bus zuletzt aufgewacht ist
  uint32_t lastRxMs = 0;
  uint32_t rxTotal = 0, txTotal = 0, txFail = 0;
  bool     canOk = false;
  char     result[64] = "-";  // Ergebnis des letzten Befehls
};
extern HeaterInfo hi;

void canBegin();
void canLoop();                         // aus loop(), blockiert max. ~5 ms
void canHeater(bool on, CmdSource src); // Start/Stopp anfordern (Ausfuehrung in canLoop)
void canBlink(int n, uint16_t onMs, uint16_t offMs);
bool canBusy();                         // laeuft gerade eine Sende-Sequenz?
bool canBlinking();
bool heaterRunningGuess(const char **why = nullptr);  // Toggle-Logik: laeuft die Heizung?
bool is470Running(uint8_t v);
bool is470Off(uint8_t v);
uint8_t heat470(uint8_t v);   // Heizungsteil (unteres Nibble) von 470 Byte 7
void canSuspend();                      // vor dem Schlafen: Treiber aus, TX sicher rezessiv
void canResume();                       // nach dem Aufwachen
