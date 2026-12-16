#include "temperature_control.h"

#include <Arduino.h>

#include "pid_controller.h"
#include "peripherals.h"

namespace {
constexpr uint32_t HEATER_WINDOW_MS = 1000UL;
constexpr float BREW_FULL_HEAT_DELTA = 6.f;
constexpr float BREW_CUTOFF_DELTA = 0.8f;

PIDController brewController(PIDConfig{
  .kp = 12.0f,
  .ki = 0.28f,
  .kd = 3.5f,
  .outputMin = 0.f,
  .outputMax = 100.f,
  .integralMin = -35.f,
  .integralMax = 35.f,
  .derivativeAlpha = 0.35f
});

uint32_t heaterWindowStart = 0;
uint32_t lastSampleMs = 0;
float brewDutyCycle = 0.f;
bool haveBrewSample = false;
bool standbyEnabled = false;

void applyDutyCycle(const float dutyCycle, const uint32_t nowMs) {
  if ((nowMs - heaterWindowStart) >= HEATER_WINDOW_MS) {
    heaterWindowStart = nowMs;
  }

  const float boundedDutyCycle = dutyCycle < 0.f ? 0.f : (dutyCycle > 100.f ? 100.f : dutyCycle);
  const float onTime = (boundedDutyCycle / 100.f) * static_cast<float>(HEATER_WINDOW_MS);

  if (static_cast<float>(nowMs - heaterWindowStart) < onTime) {
    setBoilerOn();
  } else {
    setBoilerOff();
  }
}
}

void temperatureControlInit(void) {
  standbyEnabled = false;
  temperatureControlForceOff();
}

void temperatureControlReset(void) {
  brewController.reset();
  haveBrewSample = false;
  brewDutyCycle = 0.f;
}

void temperatureControlSetStandby(bool enabled) {
  standbyEnabled = enabled;
  if (enabled) {
    temperatureControlForceOff();
  }
}

bool temperatureControlInStandby(void) {
  return standbyEnabled;
}

void temperatureControlForceOff(void) {
  setBoilerOff();
  temperatureControlReset();
}

void temperatureControlApplyBrew(const eepromValues_t& runningCfg, const SensorState& currentState, const bool brewActive) {
  const uint32_t nowMs = millis();
  const float setpoint = ACTIVE_PROFILE(runningCfg).setpoint + runningCfg.offsetTemp;
  const float sensorTemperature = currentState.temperature + runningCfg.offsetTemp;

  if (standbyEnabled || !isRawTemperatureValid(sensorTemperature) || !isRawTemperatureValid(setpoint)) {
    temperatureControlForceOff();
    return;
  }

  if (!haveBrewSample) {
    heaterWindowStart = nowMs;
  }
  // Integrate and differentiate once per measurement, but switch the SSR on
  // every loop so short pulses can end between thermocouple reads.
  if (!haveBrewSample || currentState.temperatureSampleMs != lastSampleMs) {
    haveBrewSample = true;
    lastSampleMs = currentState.temperatureSampleMs;
    const float fullHeatDelta = brewActive ? BREW_FULL_HEAT_DELTA * 0.5f : BREW_FULL_HEAT_DELTA;
    if (sensorTemperature <= setpoint - fullHeatDelta) {
      brewController.reset();
      brewDutyCycle = 100.f;
    } else if (sensorTemperature >= setpoint + BREW_CUTOFF_DELTA) {
      brewController.reset();
      brewDutyCycle = 0.f;
    } else {
      brewDutyCycle = brewController.update(setpoint, sensorTemperature, lastSampleMs);
      if (!brewActive) {
        brewDutyCycle *= 0.85f;
      }
    }
  }

  applyDutyCycle(brewDutyCycle, nowMs);
}
