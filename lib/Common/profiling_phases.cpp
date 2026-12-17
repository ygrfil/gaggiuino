/* 09:32 15/03/2023 - change triggering comment */
#include "profiling_phases.h"
#include <cmath>

//----------------------------------------------------------------------//
//------------------------- ShotSnapshot -------------------------------//
//----------------------------------------------------------------------//

ShotSnapshot buildShotSnapshot(uint32_t timeInShot, const SensorState& state, CurrentPhase& phase) {
  float targetFlow = (phase.getType() == PHASE_TYPE::PHASE_TYPE_FLOW) ? phase.getTarget() : phase.getRestriction();
  float targetPressure = (phase.getType() == PHASE_TYPE::PHASE_TYPE_PRESSURE) ? phase.getTarget() : phase.getRestriction();

  return ShotSnapshot{
    .timeInShot = timeInShot,
    .pressure = state.smoothedPressure,
    .pumpFlow = state.smoothedPumpFlow,
    .weightFlow = state.smoothedWeightFlow,
    .temperature = state.waterTemperature,
    .shotWeight = state.shotWeight,
    .waterPumped = state.waterPumped,
    .targetTemperature = -1,
    .targetPumpFlow = targetFlow,
    .targetPressure = targetPressure
  };
};

//----------------------------------------------------------------------//
//------------------------------ Phase ---------------------------------//
//----------------------------------------------------------------------//
float Phase::getTarget(uint32_t timeInPhase, const ShotSnapshot& stateAtStart) const {
  long transitionTime = fmax(0L, target.time);
  float startValue = target.start > 0.f
    ? target.start
    : type == PHASE_TYPE::PHASE_TYPE_FLOW ? stateAtStart.pumpFlow : stateAtStart.pressure;

  return mapRange(timeInPhase, 0.f, transitionTime, startValue, target.end, 1, target.curve);
}

float Phase::getRestriction() const {
  return restriction;
}

bool Phase::isStopConditionReached(SensorState& currentState, uint32_t timeInShot, ShotSnapshot stateAtPhaseStart) const {
  return stopConditions.isReached(currentState, timeInShot, stateAtPhaseStart);
}

//----------------------------------------------------------------------//
//-------------------------- StopConditions ----------------------------//
//----------------------------------------------------------------------//
bool PhaseStopConditions::isReached(SensorState& state, long timeInShot, ShotSnapshot stateAtPhaseStart) const {
  auto stopOn = this;
  uint32_t timeInPhase = timeInShot - stateAtPhaseStart.timeInShot;
  float currentWaterPumpedInPhase = state.waterPumped - stateAtPhaseStart.waterPumped;

  return (stopOn->time >= 0L && timeInPhase >= static_cast<uint32_t>(stopOn->time)) ||
    (stopOn->weight > 0.f && state.shotWeight >= stopOn->weight) ||
    (stopOn->pressureAbove > 0.f && state.controlPressure() >= stopOn->pressureAbove) ||
    (stopOn->pressureBelow > 0.f && state.controlPressure() < stopOn->pressureBelow) ||
    (stopOn->waterPumpedInPhase > 0.f && currentWaterPumpedInPhase >= stopOn->waterPumpedInPhase) ||
    (stopOn->flowAbove > 0.f && state.smoothedPumpFlow > stopOn->flowAbove) ||
    (stopOn->flowBelow > 0.f && state.smoothedPumpFlow < stopOn->flowBelow);
}

bool GlobalStopConditions::isReached(const SensorState& state, uint32_t timeInShot) {
  if ((time > 0 && timeInShot >= static_cast<uint32_t>(time)) ||
      (waterPumped > 0.f && state.waterPumped >= waterPumped)) {
    return true;
  }
  if (weight <= 0.f) return false;
  if (state.shotWeight >= weight) return true;

  // Only anticipate the half-second stop delay once output has begun.
  const float flow = state.smoothedWeightFlow;
  return timeInShot >= 1000 && state.shotWeight > 0.f && std::isfinite(flow) && flow > 0.f &&
    state.shotWeight + flow * 0.5f >= weight;
}

//----------------------------------------------------------------------//
//--------------------------- CurrentPhase -----------------------------//
//----------------------------------------------------------------------//
CurrentPhase::CurrentPhase(int index, const Phase& phase, uint32_t timeInPhase, const ShotSnapshot& shotSnapshotAtStart)
  : index(index), phase(phase), shotSnapshotAtStart(&shotSnapshotAtStart), timeInPhase(timeInPhase) {}

Phase CurrentPhase::getPhase() { return phase; }

PHASE_TYPE CurrentPhase::getType() { return phase.type; }

int CurrentPhase::getIndex() { return index; }

long CurrentPhase::getTimeInPhase() { return timeInPhase; }

float CurrentPhase::getTarget() { return phase.getTarget(timeInPhase, *shotSnapshotAtStart); }

float CurrentPhase::getRestriction() { return phase.getRestriction(); }

void CurrentPhase::update(int index, const Phase& phase, uint32_t timeInPhase) {
  CurrentPhase::index = index;
  CurrentPhase::phase = phase;
  CurrentPhase::timeInPhase = timeInPhase;
}

//----------------------------------------------------------------------//
//-------------------------- PhaseProfiler -----------------------------//
//----------------------------------------------------------------------//

PhaseProfiler::PhaseProfiler(Profile& profile) : profile(profile) {
  reset();
}

void PhaseProfiler::updatePhase(uint32_t timeInShot, SensorState& state) {
  if (profile.globalStopConditions.isReached(state, timeInShot)) {
    currentPhaseIdx = profile.phaseCount();
  }

  while (currentPhaseIdx < profile.phaseCount()) {
    const Phase& phase = profile.phases[currentPhaseIdx];
    currentPhase.update(currentPhaseIdx, phase, timeInShot - phaseChangedSnapshot.timeInShot);
    if (!phase.isStopConditionReached(state, timeInShot, phaseChangedSnapshot)) return;
    phaseChangedSnapshot = buildShotSnapshot(timeInShot, state, currentPhase);
    ++currentPhaseIdx;
  }
  currentPhase.update(-1, Phase{}, 0);
}

// Gets the profiling phase we should be in based on the timeInShot and the Sensors state
CurrentPhase& PhaseProfiler::getCurrentPhase() {
  return currentPhase;
}

bool PhaseProfiler::isFinished() {
  return currentPhaseIdx >= profile.phaseCount();
}

void PhaseProfiler::reset() {
  currentPhaseIdx = 0;
  phaseChangedSnapshot = ShotSnapshot{};
  if (profile.phases.empty()) currentPhase.update(-1, Phase{}, 0);
  else currentPhase.update(0, profile.phases.front(), 0);
}
