#pragma once
#include <Arduino.h>
// Long-term log in flash (LittleFS on the "spiffs" partition), survives reboots and power loss.
//  - log.txt / log1.txt: every event-log line with boot number and time (rotates, ~2 x 28 KB)
//  - rec/rNNNN.txt: "flight recorder" around every heater command, lamp button press, abort, ...:
//    the relevant CAN frames (0B0, 470, 180, 06C, first frame of every other ID) plus the event
//    lines from bus wake-up until 60 s after the trigger.
// Writing happens only from loop() (queued), so the flash is written rarely and in small pieces.
void plogBegin(uint32_t resetReason);
void plogLine(uint32_t ms, const char *line);   // from evlog(), any task
void plogLoop();                                // from loop(): flush queue, write recordings
void plogFlush();                               // before sleeping / rebooting
bool plogReady();

// flight recorder (called from the CAN part, loop task)
void recFrame(uint32_t id, bool ext, uint8_t dlc, const uint8_t *d, bool ownTx);
void recBusState(bool awake);
void recTrigger(const char *reason);

// time from the browser (no RTC in the car): epoch seconds UTC + offset of local time in minutes
void plogSetTime(uint32_t epoch, int tzMin);
bool plogTimeKnown();
void plogFormatTime(uint32_t ms, char *out, size_t n);   // "12.12. 07:15:03" or "+01:23:45" (uptime)

// for the web UI (any task)
String plogFilesJson();
void plogRequestClear();
void plogRequestRec();
bool plogValidName(const String &n);
uint32_t plogBootNo();
