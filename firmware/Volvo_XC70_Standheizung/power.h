#pragma once
#include <Arduino.h>

void powerBegin();
void powerLoop();              // measure battery voltage (every 200 ms, filtered)
float powerVbat();             // filtered voltage in V, NAN = not measured
float powerVbatUncal();        // without correction factor (for calibration)
bool powerVbatValid();         // measurement enabled and plausible (6..17 V)
bool powerStartAllowed();      // start allowed? (without a valid measurement: yes)
// Light sleep. gpioWake: wake as soon as CRX goes low (bus activity). timerS > 0: additional timer.
// Returns the time slept in ms.
uint32_t powerSleep(bool gpioWake, uint32_t timerS);
