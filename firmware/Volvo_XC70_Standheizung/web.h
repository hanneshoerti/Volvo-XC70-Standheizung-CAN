#pragma once
#include <Arduino.h>
void webStart();     // nach dem Einschalten des WLANs
void webStop();      // vor dem Ausschalten
void webLoop();
bool webBusy();      // Firmware-Upload oder Neustart laeuft
bool webTouched();   // seit dem letzten Aufruf eine Anfrage gekommen? (haelt das WLAN an)
bool webMaintRequested();   // Knopf "WLAN 30 min an"

// kommen aus Volvo_XC70_Standheizung.ino
uint32_t appWifiLeftS();
uint32_t appSleepCount();
uint8_t appSleepPercent();
const char *appResetReason();
