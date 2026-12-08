#pragma once
#include <Arduino.h>
// Kleines Ereignis-Log (RAM, bleibt im Leichtschlaf erhalten) + Ausgabe auf Serial.
void evlog(const char *fmt, ...);
size_t evlogCount();
// i = 0 ist der neueste Eintrag
bool evlogGet(size_t i, uint32_t &ms, const char *&msg);
