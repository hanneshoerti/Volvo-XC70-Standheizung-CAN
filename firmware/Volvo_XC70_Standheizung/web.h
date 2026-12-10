#pragma once
#include <Arduino.h>
void webStart();     // after Wi-Fi has been switched on
void webStop();      // before switching it off
void webLoop();
bool webBusy();      // firmware upload or reboot in progress
bool webTouched();   // any request since the last call? (keeps Wi-Fi on)
bool webMaintRequested();   // button "keep Wi-Fi on for 30 min"

// provided by Volvo_XC70_Standheizung.ino
uint32_t appWifiLeftS();
uint32_t appSleepCount();
uint8_t appSleepPercent();
const char *appResetReason();
