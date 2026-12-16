#include "pressure_sensor.h"

#include <Arduino.h>
#include <Wire.h>
#include <ADS1X15.h>

namespace {
ADS1015 ads(0x48);
bool adsReady = false;

bool busIdle() {
  return digitalRead(PIN_WIRE_SDA) == HIGH && digitalRead(PIN_WIRE_SCL) == HIGH;
}

bool decodePressure(int16_t counts, float& bar) {
  // 0.5–4.5 V represents 0–12 bar. Allow 0.5 bar of sensor tolerance.
  // ADS1X15 returns zero on short I2C reads, well below the live zero.
  const float measured = (counts - 166) / 111.11f;
  if (measured < PRESSURE_MIN_BAR || measured > 12.5f) {
    return false;
  }
  bar = measured;
  return true;
}
}

bool adsInit(void) {
  static bool wireStarted = false;
  adsReady = false;
  if (wireStarted) {
    Wire.end();
  }
  wireStarted = true;
  // ADS.begin() starts Wire as master on the Blackpill's default pins at
  // 100 kHz. STM32 Wire already provides a bounded bus recovery sequence.
  if (!ads.begin() || !busIdle()) {
    return false;
  }
  ads.setGain(0);      // ±6.144 V
  ads.setDataRate(4);
  ads.setMode(0);      // continuous conversion
  float firstReading;
  adsReady = decodePressure(ads.readADC(0), firstReading);
  return adsReady;
}

bool getPressure(float& bar) {
  adsReady = adsReady && busIdle() && decodePressure(ads.getValue(), bar);
  return adsReady;
}
