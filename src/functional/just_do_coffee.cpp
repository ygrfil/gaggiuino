/* 09:32 15/03/2023 - change triggering comment */
#include "just_do_coffee.h"
#include <cmath>
#include "../lcd/lcd.h"
#include "../peripherals/pressure_sensor.h"

namespace {
constexpr float DREAM_STEAM_MIN_TEMP = 110.f;
constexpr uint8_t DREAM_STEAM_PUMP_POWER = 3;

bool directModeAllowed(const SensorState &state) {
  return !temperatureControlInStandby() &&
         std::isfinite(state.pressure) && state.pressure < PRESSURE_CUTOFF_BAR &&
         std::isfinite(state.smoothedPressure) && state.smoothedPressure < PRESSURE_CUTOFF_BAR;
}

void stopDirectHeating() {
  temperatureControlForceOff();
  setPumpOff();
  setSteamBoilerRelayOff();
  setSteamValveRelayOff();
  lcdTargetState((int)HEATING::MODE_brew);
}
}

void justDoCoffee(const eepromValues_t &runningCfg, const SensorState &currentState, const bool brewActive) {
  setSteamValveRelayOff();
  setSteamBoilerRelayOff();
  temperatureControlApplyBrew(runningCfg, currentState, brewActive);
  lcdTargetState((int)HEATING::MODE_brew);
}

//#############################################################################################
//################################____STEAM_POWER_CONTROL____##################################
//#############################################################################################
void steamCtrl(const eepromValues_t &runningCfg, SensorState &currentState) {
  const float steamTempSetPoint = runningCfg.steamSetPoint + runningCfg.offsetTemp;
  const float sensorTemperature = currentState.temperature + runningCfg.offsetTemp;

  closeValve();

  if (!currentState.steamSwitchState || currentState.hotWaterSwitchState || !directModeAllowed(currentState) ||
      !isRawTemperatureValid(sensorTemperature) || !isRawTemperatureValid(steamTempSetPoint)) {
    stopDirectHeating();
    return;
  }

  temperatureControlReset();
  setSteamValveRelayOn();
  if (sensorTemperature >= steamTempSetPoint) {
    setBoilerOff();
    setSteamBoilerRelayOff();
    setPumpOff();
  } else {
    setSteamBoilerRelayOn();
    setBoilerOn();
#ifndef DREAM_STEAM_DISABLED
    // Refill only during heating. Trapped brew pressure cannot indicate demand.
    if (sensorTemperature >= DREAM_STEAM_MIN_TEMP) {
      setPumpToRawValue(DREAM_STEAM_PUMP_POWER);
    } else {
      setPumpOff();
    }
#else
    setPumpOff();
#endif
  }

  lcdTargetState((int)HEATING::MODE_steam);
}

void hotWaterMode(const SensorState &currentState) {
  closeValve();
  if (!currentState.hotWaterSwitchState || !directModeAllowed(currentState) ||
      !std::isfinite(currentState.temperature) || currentState.temperature <= 0.f ||
      currentState.temperature >= MAX_SENSOR_TEMP) {
    stopDirectHeating();
    return;
  }
  temperatureControlReset();
  setSteamValveRelayOff();
  setSteamBoilerRelayOff();
  setPumpToRawValue(80);
  if (currentState.temperature < MAX_WATER_TEMP) {
    setBoilerOn();
  } else {
    setBoilerOff();
  }
  lcdTargetState((int)HEATING::MODE_brew);
}
