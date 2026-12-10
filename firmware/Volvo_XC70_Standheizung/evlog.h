#pragma once
#include <Arduino.h>
// Small event log (RAM, survives light sleep) + output on Serial.
// Thread-safe: used from loop() and from the web server task.
void evlog(const char *fmt, ...);
// Reading: call evlogLock() first and evlogUnlock() afterwards. i = 0 is the newest entry.
void evlogLock();
void evlogUnlock();
bool evlogGet(size_t i, uint32_t &ms, const char *&msg);
