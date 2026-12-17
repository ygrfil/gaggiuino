#include "pressure_sensor.h"

#include <Arduino.h>
#include <Wire.h>
#include <ADS1X15.h>

#ifdef STARTUP_LOGGER
PressureReadTrace pressureTrace{};
#endif

namespace {
constexpr uint8_t ADS_ADDRESS = 0x48;
constexpr uint8_t CONVERSION_REGISTER = 0;
constexpr uint8_t CONFIG_REGISTER = 1;
// Bits 4:0 control the unused comparator output.
constexpr uint16_t CONFIG_MASK = 0xffe0;
constexpr uint16_t CONTINUOUS_CONFIG = 0x4080;
ADS1015 ads(ADS_ADDRESS);
const char* fault = "PRESS ADC INIT";
bool retryable = false;

bool transportFault = false;

bool fail(const char* reason, bool transport = false) {
  transportFault = transport;
  retryable = true;
  fault = reason;
  return false;
}

bool busIdle() {
  return digitalRead(PIN_WIRE_SDA) == HIGH && digitalRead(PIN_WIRE_SCL) == HIGH;
}

// ADS1X15 0.3.7 ignores register-select errors and returns zero on short
// reads. Check both transfers before interpreting a word as sensor data.
bool readRegister(uint8_t reg, uint16_t& word) {
  Wire.beginTransmission(ADS_ADDRESS);
  const bool queued = Wire.write(reg) == 1;
  if (Wire.endTransmission() != 0 || !queued) return fail("PRESS I2C WRITE", true);
  if (Wire.requestFrom(ADS_ADDRESS, uint8_t(2)) != 2) return fail("PRESS I2C READ", true);
  const int high = Wire.read();
  const int low = Wire.read();
  if (high < 0 || low < 0) return fail("PRESS I2C READ", true);
  word = (high << 8) | low;
#ifdef STARTUP_LOGGER
  // Observe the checked transfers themselves, without a second ADC read.
  if (reg == CONVERSION_REGISTER) {
    pressureTrace.conversion = word;
    pressureTrace.haveConversion = true;
  } else if (reg == CONFIG_REGISTER) {
    pressureTrace.config = word;
    pressureTrace.haveConfig = true;
  }
#endif
  return true;
}

bool readConversion(float& bar, int16_t* diagnosticCounts = nullptr) {
#ifdef STARTUP_LOGGER
  pressureTrace = {};
#endif
  if (!busIdle()) return fail("PRESS I2C BUS", true);
  if (ads.getError() != 0) return fail("PRESS ADC CONFIG");
  // The checked register transfers also verify that the ADC responds.
  uint16_t word, config;
  if (!readRegister(CONVERSION_REGISTER, word)) return false;
  // A reset or a different channel, gain or mode can still give a plausible
  // conversion. Verify AIN0 vs ground, ±6.144 V and continuous 1600 SPS.
  if (!readRegister(CONFIG_REGISTER, config)) return false;
  if ((config & CONFIG_MASK) != CONTINUOUS_CONFIG) return fail("PRESS ADC CONFIG");
  // ADS1015 results are signed, left-justified 12-bit samples.
  if (word & 0x000f) return fail("PRESS ADC DATA");
  const int16_t counts = static_cast<int16_t>(word) / 16;
  if (diagnosticCounts) {
    *diagnosticCounts = counts;
    return true;
  }
  bar = PRESSURE_CALIBRATION.bar(counts);
  return true;
}
}

const char* pressureFault() {
  return fault;
}

bool pressureTransportFailed() {
  return fault && transportFault;
}

bool pressureFaultRetryable() {
  return retryable;
}

uint32_t pressureRetryDelayMs() {
  return 500;
}

#ifdef PRESSURE_DIAGNOSTIC
bool readDiagnosticCounts(int16_t& counts) {
  float unused;
  return readConversion(unused, &counts);
}
#endif

bool adsInit(float& bar) {
  static bool wireStarted = false;
  if (wireStarted) Wire.end();
  wireStarted = true;
#if defined(ARDUINO_ARCH_STM32)
  // Select the Blackpill pin overload. Plain int arguments can select
  // begin(address, generalCall) and put the STM32 into slave mode.
  Wire.begin(static_cast<uint32_t>(PIN_WIRE_SDA), static_cast<uint32_t>(PIN_WIRE_SCL));
#else
  Wire.begin();
#endif
  Wire.setClock(100000);
  if (!ads.begin()) return fail("PRESS ADC INIT");
  ads.setGain(0);
  ads.setDataRate(4);
  // Blackpill startup: prime AIN0 once and discard the result. In
  // continuous mode readADC uses a fixed delay, never the single-shot poll.
  ads.setMode(0);
  (void)ads.readADC(0);
  // Let continuous mode run for a full sample interval with outputs off.
  delay(PRESSURE_SAMPLE_MS);
  if (!readConversion(bar)) return false;
  retryable = false;
  fault = nullptr;
  return true;
}

bool getPressure(float& bar, const char** recovered) {
  if (recovered) *recovered = nullptr;
  if (fault && !(recovered && pressureTransportFailed())) return false;
  if (readConversion(bar)) {
    fault = nullptr;
    retryable = false;
    return true;
  }
  // Keep bench captures single-attempt. Retry once on an idle bus in operation.
  if (!recovered || !transportFault || !busIdle()) return false;
  const char* reason = fault;
  if (!readConversion(bar)) return false;
  *recovered = reason;
  fault = nullptr;
  retryable = false;
  return true;
}
