#include "evlog.h"
#include <stdarg.h>

static const size_t LOG_N = 40, LOG_LEN = 96;
static char lines[LOG_N][LOG_LEN];
static uint32_t stamps[LOG_N];
static size_t head = 0;   // Anzahl geschriebener Eintraege

void evlog(const char *fmt, ...) {
  char *buf = lines[head % LOG_N];
  va_list ap; va_start(ap, fmt);
  vsnprintf(buf, LOG_LEN, fmt, ap);
  va_end(ap);
  stamps[head % LOG_N] = millis();
  head++;
  Serial.printf("[%7lu] %s\n", (unsigned long)(millis() / 1000), buf);
}

size_t evlogCount() { return head < LOG_N ? head : LOG_N; }

bool evlogGet(size_t i, uint32_t &ms, const char *&msg) {
  if (i >= evlogCount()) return false;
  size_t idx = (head - 1 - i) % LOG_N;
  ms = stamps[idx]; msg = lines[idx];
  return true;
}
