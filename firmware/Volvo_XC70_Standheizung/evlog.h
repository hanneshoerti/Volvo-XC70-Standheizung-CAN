#pragma once
#include <Arduino.h>
// Kleines Ereignis-Log (RAM, bleibt im Leichtschlaf erhalten) + Ausgabe auf Serial.
// Thread-sicher: wird aus loop() und aus dem Webserver-Task benutzt.
void evlog(const char *fmt, ...);
// Lesen: vorher evlogLock(), danach evlogUnlock(). i = 0 ist der neueste Eintrag.
void evlogLock();
void evlogUnlock();
bool evlogGet(size_t i, uint32_t &ms, const char *&msg);
