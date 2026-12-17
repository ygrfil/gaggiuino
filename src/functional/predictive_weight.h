#ifndef PREDICTIVE_WEIGHT_H
#define PREDICTIVE_WEIGHT_H

#include <cmath>
#include "profiling_phases.h"
#include "sensors_state.h"
#include "../eeprom_data/eeprom_data.h"

extern int preInfusionFinishedPhaseIdx;

class PredictiveWeight {
private:
  bool outputFlowStarted = false;
  bool isForceStarted = false;
  float preinfusionPeak = 0.f;
  float puckResistance = 0.f;
  float previousPulseFlow = 0.f;
  uint32_t sincePulseMs = 0;

public:
  bool isOutputFlow() const {
    return outputFlowStarted;
  }

  // Pressure is sampled faster than flow. A brief peak can start the soak
  // between two pulse counts, before the next weight update.
  void observePressure(const SensorState& state) {
    const float pressure = state.controlPressure();
    if (pressure > preinfusionPeak) preinfusionPeak = pressure;
  }

  // Compare flow on the same samples as puck resistance. At low duty,
  // comparing every pulse against an empty window looks like acceleration.
  float flowChangeSpeed(float smoothedFlow, long clicks, uint32_t elapsedMs) {
    sincePulseMs += elapsedMs;
    if (clicks <= 0 || !sincePulseMs) return 0.f;
    const float change = (smoothedFlow - previousPulseFlow) * 1000.f / sincePulseMs;
    previousPulseFlow = smoothedFlow;
    sincePulseMs = 0;
    return change;
  }

  void update(const SensorState& state, CurrentPhase& phase, const eepromValues_t& cfg, bool manual = false) {
    if (outputFlowStarted) return;
    if (!manual && (cfg.activeProfile >= MAX_PROFILES || phase.getIndex() < 0)) return;
    if (!std::isfinite(state.smoothedPressure) || !std::isfinite(state.waterPumped) ||
        !std::isfinite(state.smoothedPumpFlow) || !std::isfinite(state.pumpClicks)) return;

    // Keep the calibrated 65 mL fallback for low-pressure shots.
    if (isForceStarted || state.waterPumped >= 65.f) {
      outputFlowStarted = true;
      return;
    }

    if (!manual && phase.getIndex() < preInfusionFinishedPhaseIdx) {
      // The soak may be a pressure phase after a flow-based preinfusion.
      const auto& profile = ACTIVE_PROFILE(cfg);
      const bool flowPreinfusion = profile.preinfusionFlowState;
      const auto soakTime = flowPreinfusion ? profile.soakTimeFlow : profile.soakTimePressure;
      const float target = flowPreinfusion ? profile.preinfusionFlowPressureTarget : profile.preinfusionBar;
      if (profile.preinfusionState && profile.soakState && soakTime > 0 && target > 0.f) {
        observePressure(state);
        if (preinfusionPeak >= target && target - state.controlPressure() > 1.f) outputFlowStarted = true;
        return;
      }
    }

    if (state.smoothedPumpFlow <= 0.f || state.pumpClicks <= 0.f) return;
    const float resistance = state.smoothedPressure * 1000.f / state.smoothedPumpFlow;
    if (!std::isfinite(resistance)) return;
    const float resistanceDelta = resistance - puckResistance;
    puckResistance = resistance;

    if (state.smoothedPressure < 2.1f) return;
    if (!manual && phase.getType() == PHASE_TYPE::PHASE_TYPE_PRESSURE) {
      if (!std::isfinite(state.pressureChangeSpeed) || !std::isfinite(state.pumpFlowChangeSpeed) ||
          fabsf(state.pressureChangeSpeed) > 5.f || fabsf(state.pumpFlowChangeSpeed) > 2.f ||
          resistanceDelta > 500.f || puckResistance < 1100.f) return;
    }

    // The original empirical threshold reduces to a limit on mL per click.
    constexpr float maxFlowPerClick = 0.015f * 0.0026f / 0.0002964f;
    outputFlowStarted = state.smoothedPumpFlow <= state.pumpClicks * maxFlowPerClick;
  }

  void accumulate(SensorState& state, float pulseVolumeMl) const {
    if (!std::isfinite(pulseVolumeMl) || pulseVolumeMl < 0.f) return;
    // Smoothed rates can persist between pulses. Only measured pulse counts add volume.
    state.waterPumped += pulseVolumeMl;
    if (!outputFlowStarted) return;
    state.weightFlow = state.pumpFlow;
    state.smoothedWeightFlow = state.smoothedPumpFlow;
    state.shotWeight += pulseVolumeMl;
    state.weight = state.shotWeight;
  }

  void setIsForceStarted(bool value) {
    isForceStarted = value;
  }

  void reset() {
    puckResistance = 0.f;
    previousPulseFlow = 0.f;
    sincePulseMs = 0;
    isForceStarted = false;
    outputFlowStarted = false;
    preinfusionPeak = 0.f;
  }
};

#endif
