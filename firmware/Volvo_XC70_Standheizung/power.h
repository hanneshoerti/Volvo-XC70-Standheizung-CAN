#pragma once
#include <Arduino.h>

void powerBegin();
void powerLoop();              // Batteriespannung messen (alle 200 ms, gefiltert)
float powerVbat();             // gefilterte Spannung in V, NAN = nicht gemessen
float powerVbatUncal();        // ohne Korrekturfaktor (fuer die Kalibrierung)
bool powerVbatValid();         // Messung aktiv und plausibel (6..17 V)
bool powerStartAllowed();      // Start erlaubt? (ohne gueltige Messung: ja)
// Leichtschlaf. gpioWake: wecken, sobald CRX Low wird (Busaktivitaet). timerS > 0: zusaetzlich Timer.
// Gibt die Schlafdauer in ms zurueck.
uint32_t powerSleep(bool gpioWake, uint32_t timerS);
