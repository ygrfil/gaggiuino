#pragma once

#include <cmath>
#include <cstring>

#include "eeprom_data.h"
#include "pressure_controller.h"

// EEPROM values arrive as raw bytes. Check bool representations before reading them.
inline bool validStoredBool(const bool &value) {
  static_assert(sizeof(bool) == 1, "EEPROM layout assumes one-byte bool");
  uint8_t byte;
  std::memcpy(&byte, &value, sizeof(byte));
  return byte <= 1;
}

inline bool eepromProfileValid(const eepromValues_t::profile_t &p) {
  if (!std::memchr(p.name, '\0', sizeof(p.name)) || std::strchr(p.name, '"')) return false;
  if (!validStoredBool(p.preinfusionState) || !validStoredBool(p.preinfusionFlowState) ||
      !validStoredBool(p.preinfusionPressureAbove) || !validStoredBool(p.soakState) ||
      !validStoredBool(p.tpState) || !validStoredBool(p.tpType) ||
      !validStoredBool(p.profilingState) || !validStoredBool(p.mfProfileState) ||
      !validStoredBool(p.stopOnWeightState)) return false;

  auto within = [](float value, float limit) {
    return std::isfinite(value) && value >= 0.f && value <= limit;
  };
  auto pressure = [&](float value) { return within(value, MAX_BREW_PRESSURE_BAR); };
  auto flow = [&](float value) { return within(value, 15.f); };

  return p.setpoint >= 1 && p.setpoint <= 105 &&
    p.preinfusionSec <= 300 && p.preinfusionFlowTime <= 300 &&
    pressure(p.preinfusionBar) && pressure(p.preinfusionFlowPressureTarget) &&
    flow(p.preinfusionFlowVol) && flow(p.preinfusionPressureFlowTarget) &&
    within(p.preinfusionFilled, 1000.f) && within(p.preinfusionWeightAbove, 300.f) &&
    p.soakTimePressure <= 300 && p.soakTimeFlow <= 300 &&
    pressure(p.soakKeepPressure) && flow(p.soakKeepFlow) &&
    pressure(p.soakBelowPressure) && pressure(p.soakAbovePressure) && within(p.soakAboveWeight, 300.f) &&
    p.preinfusionRamp <= 300 && p.preinfusionRampSlope <= 4 &&
    pressure(p.tpProfilingStart) && pressure(p.tpProfilingFinish) &&
    p.tpProfilingHold <= 300 && flow(p.tpProfilingHoldLimit) &&
    p.tpProfilingSlope <= 300 && p.tpProfilingSlopeShape <= 4 && flow(p.tpProfilingFlowRestriction) &&
    flow(p.tfProfileStart) && flow(p.tfProfileEnd) &&
    p.tfProfileHold <= 300 && pressure(p.tfProfileHoldLimit) &&
    p.tfProfileSlope <= 300 && p.tfProfileSlopeShape <= 4 && pressure(p.tfProfilingPressureRestriction) &&
    pressure(p.mpProfilingStart) && pressure(p.mpProfilingFinish) &&
    p.mpProfilingSlope <= 300 && p.mpProfilingSlopeShape <= 4 && flow(p.mpProfilingFlowRestriction) &&
    flow(p.mfProfileStart) && flow(p.mfProfileEnd) &&
    p.mfProfileSlope <= 300 && p.mfProfileSlopeShape <= 4 && pressure(p.mfProfilingPressureRestriction) &&
    within(p.shotDose, 100.f) && within(p.shotStopOnCustomWeight, 300.f) && p.shotPreset <= 4 &&
    (!p.stopOnWeightState || p.shotStopOnCustomWeight >= 1.f || p.shotDose * p.shotPreset >= 1.f);
}

inline bool eepromValuesValid(const eepromValues_t &values) {
  if (values.activeProfile >= MAX_PROFILES ||
      values.steamSetPoint < 1 || values.steamSetPoint > 165 ||
      values.offsetTemp > 20 || values.steamSetPoint + values.offsetTemp >= 170 ||
      !values.mainDivider || !values.brewDivider ||
      (values.powerLineFrequency != 50 && values.powerLineFrequency != 60) ||
      !std::isfinite(values.pumpFlowAtZero) ||
      values.pumpFlowAtZero < 0.210f || values.pumpFlowAtZero > 0.310f ||
      values.scalesF1 < -20000 || values.scalesF1 > 20000 ||
      values.scalesF2 < -20000 || values.scalesF2 > 20000 ||
      !validStoredBool(values.warmupState) || !validStoredBool(values.homeOnShotFinish) ||
      !validStoredBool(values.brewDeltaState) || !validStoredBool(values.basketPrefill) ||
      !validStoredBool(values.ledState) || !validStoredBool(values.ledDisco)) return false;
  for (const auto &profile : values.profiles) {
    if (!eepromProfileValid(profile)) return false;
  }
  return true;
}
