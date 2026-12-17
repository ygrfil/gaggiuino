/* 09:32 15/03/2023 - change triggering comment */
#ifndef DEFAULT_PROFILES_H
#define DEFAULT_PROFILES_H

#include <Arduino.h>
#include "eeprom_data.h"

#include <cstring>
#include <initializer_list>

namespace {
  constexpr eepromValues_t::profile_t defaultsProfile[MAX_PROFILES] = {
    {"Rao Best Practice",/*pi*/true, true, 0, 0.f, 3.f, 5, 3.f, 0.f, 0, true, 0.f,/*sk*/true, 8, 8, 0.f, 0.f, 0.f, 0.f, 0.f, 1, 2,/*tp*/true, false, 4.f, 9.f, 0, 0.f, 6, 0, 0.f, 0.f, 2.5f, 0, 9.f, 6, 0, 9.f,/*pf*/true, true, 0.f, 0.f, 20, 0, 2.5f, 2.5f, 2.f, 20, 0, 9.f,/*other*/ 92, false, 18.f, 0.f, 2},  // profile 0
    {"Classic 9 Bar",/*pi*/false, false, 0, 0.f, 0.f, 0, 0.f, 0.f, 0, false, 0.f,/*sk*/false, 0, 0, 0.f, 0.f, 0.f, 0.f, 0.f, 0, 0,/*tp*/false, false, 0.f, 0.f, 0, 0.f, 0, 0, 0.f, 0.f, 0.f, 0, 0.f, 0, 0, 0.f,/*pf*/true, false, 9.f, 9.f, 0, 0, 0.f, 0.f, 0.f, 0, 0, 0.f,/*other*/ 93, false, 18.f, 0.f, 2},  // profile 1
    {"Light Roast Flow",/*pi*/true, true, 0, 0.f, 4.f, 6, 2.5f, 0.f, 0, false, 0.f,/*sk*/false, 0, 0, 0.f, 0.f, 0.f, 0.f, 0.f, 1, 2,/*tp*/false, false, 0.f, 0.f, 0, 0.f, 0, 0, 0.f, 0.f, 0.f, 0, 0.f, 0, 0, 0.f,/*pf*/true, true, 0.f, 0.f, 0, 0, 0.f, 2.5f, 3.5f, 25, 0, 9.f,/*other*/ 94, false, 20.f, 0.f, 2},  // profile 2
    {"Blooming Espresso",/*pi*/true, true, 0, 0.f, 4.f, 20, 7.f, 0.f, 0, true, 0.f,/*sk*/true, 0, 30, 0.f, 0.f, 0.6f, 0.f, 0.f, 5, 2,/*tp*/true, true, 0.f, 0.f, 0, 0.f, 0, 0, 0.f, 2.f, 2.f, 1, 9.f, 0, 4, 9.f,/*pf*/true, true, 0.f, 0.f, 0, 0, 0.f, 2.f, 2.f, 15, 0, 6.f,/*other*/ 93, false, 18.f, 0.f, 2},  // profile 3
    {"Dark Roast Comfort",/*pi*/true, false, 4, 2.5f, 0.f, 0, 0.f, 0.f, 0, false, 0.f,/*sk*/false, 0, 0, 0.f, 0.f, 0.f, 0.f, 0.f, 3, 2,/*tp*/true, false, 2.5f, 6.5f, 2, 0.f, 3, 0, 0.f, 0.f, 0.f, 0, 0.f, 0, 0, 0.f,/*pf*/true, false, 6.5f, 6.f, 22, 0, 2.f, 0.f, 0.f, 0, 0, 0.f,/*other*/ 88, false, 19.f, 0.f, 2}  // profile 4
  };

  inline eepromValues_t getEepromDefaults() {
    eepromValues_t values{};
    for (int i = 0; i < MAX_PROFILES; ++i) {
      values.profiles[i] = defaultsProfile[i];
    }
    values.steamSetPoint = 155;
    values.offsetTemp = 7;
    values.hpwr = 550;
    values.mainDivider = 5;
    values.brewDivider = 3;
    values.powerLineFrequency = 50;
    values.lcdSleep = 16;
    values.pumpFlowAtZero = 0.2225f;
    values.ledState = true;
    values.ledDisco = true;
    values.ledR = 9;
    values.ledB = 9;
    return values;
  }

  // Compare fields because v13 left padding and bytes after the name terminator uninitialized.
  inline bool sameProfile(const eepromValues_t::profile_t &a, const eepromValues_t::profile_t &b) {
    return std::strcmp(a.name, b.name) == 0 &&
      a.preinfusionState == b.preinfusionState &&
      a.preinfusionFlowState == b.preinfusionFlowState &&
      a.preinfusionSec == b.preinfusionSec &&
      a.preinfusionBar == b.preinfusionBar &&
      a.preinfusionFlowVol == b.preinfusionFlowVol &&
      a.preinfusionFlowTime == b.preinfusionFlowTime &&
      a.preinfusionFlowPressureTarget == b.preinfusionFlowPressureTarget &&
      a.preinfusionPressureFlowTarget == b.preinfusionPressureFlowTarget &&
      a.preinfusionFilled == b.preinfusionFilled &&
      a.preinfusionPressureAbove == b.preinfusionPressureAbove &&
      a.preinfusionWeightAbove == b.preinfusionWeightAbove &&
      a.soakState == b.soakState &&
      a.soakTimePressure == b.soakTimePressure &&
      a.soakTimeFlow == b.soakTimeFlow &&
      a.soakKeepPressure == b.soakKeepPressure &&
      a.soakKeepFlow == b.soakKeepFlow &&
      a.soakBelowPressure == b.soakBelowPressure &&
      a.soakAbovePressure == b.soakAbovePressure &&
      a.soakAboveWeight == b.soakAboveWeight &&
      a.preinfusionRamp == b.preinfusionRamp &&
      a.preinfusionRampSlope == b.preinfusionRampSlope &&
      a.tpState == b.tpState &&
      a.tpType == b.tpType &&
      a.tpProfilingStart == b.tpProfilingStart &&
      a.tpProfilingFinish == b.tpProfilingFinish &&
      a.tpProfilingHold == b.tpProfilingHold &&
      a.tpProfilingHoldLimit == b.tpProfilingHoldLimit &&
      a.tpProfilingSlope == b.tpProfilingSlope &&
      a.tpProfilingSlopeShape == b.tpProfilingSlopeShape &&
      a.tpProfilingFlowRestriction == b.tpProfilingFlowRestriction &&
      a.tfProfileStart == b.tfProfileStart &&
      a.tfProfileEnd == b.tfProfileEnd &&
      a.tfProfileHold == b.tfProfileHold &&
      a.tfProfileHoldLimit == b.tfProfileHoldLimit &&
      a.tfProfileSlope == b.tfProfileSlope &&
      a.tfProfileSlopeShape == b.tfProfileSlopeShape &&
      a.tfProfilingPressureRestriction == b.tfProfilingPressureRestriction &&
      a.profilingState == b.profilingState &&
      a.mfProfileState == b.mfProfileState &&
      a.mpProfilingStart == b.mpProfilingStart &&
      a.mpProfilingFinish == b.mpProfilingFinish &&
      a.mpProfilingSlope == b.mpProfilingSlope &&
      a.mpProfilingSlopeShape == b.mpProfilingSlopeShape &&
      a.mpProfilingFlowRestriction == b.mpProfilingFlowRestriction &&
      a.mfProfileStart == b.mfProfileStart &&
      a.mfProfileEnd == b.mfProfileEnd &&
      a.mfProfileSlope == b.mfProfileSlope &&
      a.mfProfileSlopeShape == b.mfProfileSlopeShape &&
      a.mfProfilingPressureRestriction == b.mfProfilingPressureRestriction &&
      a.setpoint == b.setpoint &&
      a.stopOnWeightState == b.stopOnWeightState &&
      a.shotDose == b.shotDose &&
      a.shotStopOnCustomWeight == b.shotStopOnCustomWeight &&
      a.shotPreset == b.shotPreset;
  }

  // The owner's manual-stop recipes kept the old 600/650 mL exits.
  // Clear each pair together so later soak edits survive a reboot.
  inline void updateManualSoaks(eepromValues_t &values) {
    auto &rao = values.profiles[0];
    if (!rao.stopOnWeightState && rao.preinfusionFilled == 600.f && rao.soakBelowPressure == 4.f &&
        std::strcmp(rao.name, defaultsProfile[0].name) == 0) {
      rao.preinfusionFilled = 0.f;
      rao.soakBelowPressure = 0.f;
    }
    auto &bloom = values.profiles[3];
    if (!bloom.stopOnWeightState && bloom.preinfusionFilled == 650.f && bloom.soakAboveWeight == 5.f &&
        std::strcmp(bloom.name, defaultsProfile[3].name) == 0) {
      bloom.preinfusionFilled = 0.f;
      bloom.soakAboveWeight = 0.f;
    }
  }

  inline void migrateStockProfilesV13(eepromValues_t &values) {
    for (int i : {0, 3, 4}) {
      auto old = defaultsProfile[i];
      old.stopOnWeightState = true;
      if (i == 3) old.soakAboveWeight = 5.f;
      old.preinfusionFilled = (i == 3) ? 650.f : 600.f;
      if (i == 0) old.soakBelowPressure = 4.f;
      if (sameProfile(values.profiles[i], old)) {
        values.profiles[i] = defaultsProfile[i];
      }
    }
  }
}

#endif
