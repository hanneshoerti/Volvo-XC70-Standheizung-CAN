#include "power.h"
#include "config.h"
#include "settings.h"
#include "evlog.h"
#include "can_ctrl.h"
#include <esp_sleep.h>
#include <driver/gpio.h>
#include <math.h>

static float vFilt = NAN, vRawFilt = NAN;
static uint32_t lastSample = 0;

void powerBegin() {
#if PIN_VBAT >= 0
  analogReadResolution(12);
  analogSetPinAttenuation(PIN_VBAT, ADC_11db);   // range up to approx. 3.1 V at the pin = approx. 17 V battery
#endif
}

static float readUncal() {
#if PIN_VBAT >= 0
  uint32_t sum = 0;
  for (int i = 0; i < 8; i++) sum += analogReadMilliVolts(PIN_VBAT);   // factory-calibrated (eFuse)
  return sum / 8.0f / 1000.0f * VBAT_DIVIDER;
#else
  return NAN;
#endif
}

void powerLoop() {
  if (!settings.vbatEnabled || PIN_VBAT < 0) { vFilt = vRawFilt = NAN; return; }
  if (!isnan(vRawFilt) && millis() - lastSample < 200) return;
  lastSample = millis();
  float v = readUncal();
  vRawFilt = isnan(vRawFilt) ? v : vRawFilt + (v - vRawFilt) * 0.1f;   // approx. 2 s time constant
  vFilt = vRawFilt * settings.vbatCal;
}

float powerVbat() { return vFilt; }
float powerVbatUncal() { return vRawFilt; }
bool powerVbatValid() { return settings.vbatEnabled && !isnan(vFilt) && vFilt > 6.0f && vFilt < 17.0f; }
bool powerStartAllowed() { return !powerVbatValid() || vFilt >= settings.vMinStart; }

uint32_t powerSleep(bool gpioWake, uint32_t timerS) {
  canSuspend();
  Serial.flush();
  if (gpioWake) {
    gpio_wakeup_enable((gpio_num_t)PIN_CAN_RX, GPIO_INTR_LOW_LEVEL);   // dominant bit = low at CRX
    esp_sleep_enable_gpio_wakeup();
  }
  if (timerS) esp_sleep_enable_timer_wakeup((uint64_t)timerS * 1000000ULL);
  uint32_t t0 = millis();
  esp_light_sleep_start();
  uint32_t slept = millis() - t0;   // millis() keeps running during light sleep
  esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);
  if (gpioWake) gpio_wakeup_disable((gpio_num_t)PIN_CAN_RX);
  canResume();
  vFilt = vRawFilt = NAN;   // discard old reading, measured again right away
  powerLoop();
  return slept;
}
