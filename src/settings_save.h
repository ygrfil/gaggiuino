#pragma once

#include "lcd/lcd_protocol.h"

// The live profile may differ from the last saved one. Merge just the fields
// read by lcdFetchPage, leaving edits on other pages and hidden modes unsaved.
inline bool stageSettingsPage(NextionPage page, const eepromValues_t &edited, eepromValues_t &stored) {
  const auto index = edited.activeProfile;
  if (index >= MAX_PROFILES) return false;
  const auto &in = edited.profiles[index];
  auto &out = stored.profiles[index];

  switch (page) {
    case NextionPage::BrewMore:
      stored.homeOnShotFinish = edited.homeOnShotFinish;
      stored.basketPrefill = edited.basketPrefill;
      stored.brewDeltaState = edited.brewDeltaState;
      break;
    case NextionPage::BrewPreinfusion:
      out.preinfusionState = in.preinfusionState;
      out.preinfusionFlowState = in.preinfusionFlowState;
      if (in.preinfusionFlowState) {
        out.preinfusionFlowTime = in.preinfusionFlowTime;
        out.preinfusionFlowVol = in.preinfusionFlowVol;
        out.preinfusionFlowPressureTarget = in.preinfusionFlowPressureTarget;
      } else {
        out.preinfusionSec = in.preinfusionSec;
        out.preinfusionPressureFlowTarget = in.preinfusionPressureFlowTarget;
        out.preinfusionBar = in.preinfusionBar;
      }
      out.preinfusionFilled = in.preinfusionFilled;
      out.preinfusionPressureAbove = in.preinfusionPressureAbove;
      out.preinfusionWeightAbove = in.preinfusionWeightAbove;
      break;
    case NextionPage::BrewSoak:
      out.soakState = in.soakState;
      if (in.preinfusionFlowState) out.soakTimeFlow = in.soakTimeFlow;
      else out.soakTimePressure = in.soakTimePressure;
      out.soakKeepPressure = in.soakKeepPressure;
      out.soakKeepFlow = in.soakKeepFlow;
      out.soakBelowPressure = in.soakBelowPressure;
      out.soakAbovePressure = in.soakAbovePressure;
      out.soakAboveWeight = in.soakAboveWeight;
      out.preinfusionRamp = in.preinfusionRamp;
      out.preinfusionRampSlope = in.preinfusionRampSlope;
      break;
    case NextionPage::BrewProfiling:
      out.profilingState = in.profilingState;
      out.mfProfileState = in.mfProfileState;
      if (in.mfProfileState) {
        out.mfProfileStart = in.mfProfileStart;
        out.mfProfileEnd = in.mfProfileEnd;
        out.mfProfileSlope = in.mfProfileSlope;
        out.mfProfileSlopeShape = in.mfProfileSlopeShape;
        out.mfProfilingPressureRestriction = in.mfProfilingPressureRestriction;
      } else {
        out.mpProfilingStart = in.mpProfilingStart;
        out.mpProfilingFinish = in.mpProfilingFinish;
        out.mpProfilingSlope = in.mpProfilingSlope;
        out.mpProfilingSlopeShape = in.mpProfilingSlopeShape;
        out.mpProfilingFlowRestriction = in.mpProfilingFlowRestriction;
      }
      break;
    case NextionPage::BrewTransitionProfile:
      out.tpState = in.tpState;
      out.tpType = in.tpType;
      if (in.tpType) {
        out.tfProfileStart = in.tfProfileStart;
        out.tfProfileEnd = in.tfProfileEnd;
        out.tfProfileHold = in.tfProfileHold;
        out.tfProfileHoldLimit = in.tfProfileHoldLimit;
        out.tfProfileSlope = in.tfProfileSlope;
        out.tfProfileSlopeShape = in.tfProfileSlopeShape;
        out.tfProfilingPressureRestriction = in.tfProfilingPressureRestriction;
      } else {
        out.tpProfilingStart = in.tpProfilingStart;
        out.tpProfilingFinish = in.tpProfilingFinish;
        out.tpProfilingHold = in.tpProfilingHold;
        out.tpProfilingHoldLimit = in.tpProfilingHoldLimit;
        out.tpProfilingSlope = in.tpProfilingSlope;
        out.tpProfilingSlopeShape = in.tpProfilingSlopeShape;
        out.tpProfilingFlowRestriction = in.tpProfilingFlowRestriction;
      }
      break;
    case NextionPage::SettingsBoiler:
      out.setpoint = in.setpoint;
      stored.steamSetPoint = edited.steamSetPoint;
      stored.offsetTemp = edited.offsetTemp;
      stored.hpwr = edited.hpwr;
      stored.mainDivider = edited.mainDivider;
      stored.brewDivider = edited.brewDivider;
      break;
    case NextionPage::SettingsSystem:
      stored.lcdSleep = edited.lcdSleep;
      stored.warmupState = edited.warmupState;
      stored.scalesF1 = edited.scalesF1;
      stored.scalesF2 = edited.scalesF2;
      stored.pumpFlowAtZero = edited.pumpFlowAtZero;
      break;
    case NextionPage::ShotSettings:
      out.stopOnWeightState = in.stopOnWeightState;
      out.shotDose = in.shotDose;
      out.shotStopOnCustomWeight = in.shotStopOnCustomWeight;
      out.shotPreset = in.shotPreset;
      break;
    case NextionPage::Led:
      stored.ledState = edited.ledState;
      stored.ledDisco = edited.ledDisco;
      stored.ledR = edited.ledR;
      stored.ledG = edited.ledG;
      stored.ledB = edited.ledB;
      break;
    default:
      return false;
  }
  return true;
}

inline bool saveSettingsPage(NextionPage page, const eepromValues_t &edited) {
  auto stored = eepromGetCurrentValues();
  return stageSettingsPage(page, edited, stored) && eepromSaveIfChanged(stored);
}
