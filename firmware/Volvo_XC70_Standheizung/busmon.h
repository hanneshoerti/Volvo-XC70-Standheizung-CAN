#pragma once
#include <Arduino.h>
// Live bus monitor for the web UI: per-ID table (last data, count) and a list of changes of the
// relevant messages. Costs a few microseconds per frame; shown only while the page is open.
void busmonFrame(uint32_t id, bool ext, uint8_t dlc, const uint8_t *d, bool ownTx);
void busmonBusState(bool awake);
String busmonJson();
