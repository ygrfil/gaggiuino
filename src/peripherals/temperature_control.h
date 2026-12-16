#ifndef TEMPERATURE_CONTROL_H
#define TEMPERATURE_CONTROL_H

#include <cmath>
#include "eeprom_data/eeprom_data.h"
#include "sensors_state.h"

constexpr float MAX_SENSOR_TEMP = 170.f;

inline bool isRawTemperatureValid(float raw) {
  return std::isfinite(raw) && raw > 0.f && raw < MAX_SENSOR_TEMP;
}

void temperatureControlInit(void);
void temperatureControlReset(void);
void temperatureControlSetStandby(bool enabled);
bool temperatureControlInStandby(void);
void temperatureControlForceOff(void);
void temperatureControlApplyBrew(const eepromValues_t& runningCfg, const SensorState& currentState, bool brewActive);

#endif
