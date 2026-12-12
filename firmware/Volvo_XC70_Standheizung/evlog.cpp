#include "evlog.h"
#include <stdarg.h>
#include "plog.h"

static const size_t LOG_N = 40, LOG_LEN = 96;
static char lines[LOG_N][LOG_LEN];
static uint32_t stamps[LOG_N];
static size_t head = 0;   // number of entries written
static SemaphoreHandle_t mtx = nullptr;

static void ensureMtx() { if (!mtx) mtx = xSemaphoreCreateRecursiveMutex(); }
void evlogLock() { ensureMtx(); xSemaphoreTakeRecursive(mtx, portMAX_DELAY); }
void evlogUnlock() { xSemaphoreGiveRecursive(mtx); }

void evlog(const char *fmt, ...) {
  char buf[LOG_LEN];
  va_list ap; va_start(ap, fmt);
  vsnprintf(buf, LOG_LEN, fmt, ap);
  va_end(ap);
  evlogLock();
  memcpy(lines[head % LOG_N], buf, LOG_LEN);
  stamps[head % LOG_N] = millis();
  head++;
  evlogUnlock();
  plogLine(millis(), buf);   // long-term log in flash (queued, written from loop)
  Serial.printf("[%7lu] %s\n", (unsigned long)(millis() / 1000), buf);
}

bool evlogGet(size_t i, uint32_t &ms, const char *&msg) {
  size_t n = head < LOG_N ? head : LOG_N;
  if (i >= n) return false;
  size_t idx = (head - 1 - i) % LOG_N;
  ms = stamps[idx]; msg = lines[idx];
  return true;
}
