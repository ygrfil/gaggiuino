/* 09:32 15/03/2023 - change triggering comment */
#include "pump.h"
#include "pindef.h"
#include <PSM.h>
#include <cmath>
#include "internal_watchdog.h"
#include "pressure_calibration.h"
#include "pressure_controller.h"

PSM pump(zcPin, dimmerPin, PUMP_RANGE, ZC_MODE, 1, 6);

namespace {
float flowPerClickAtZeroBar = 0.f;
int maxPumpClicksPerSecond = 0;
float frequencyMultiplier = 0.f;
PressureController pressureController;
uint8_t commandedDuty = 0;

void commandPump(uint8_t duty) {
  commandedDuty = duty;
  pump.set(duty);
}
}

uint8_t pumpCommand() {
  return commandedDuty;
}

// Initialising some pump specific specs, mainly:
// - max pump clicks(dependant on region power grid spec)
// - pump clicks at 0 pressure in the system
void pumpInit(const int powerLineFrequency, const float pumpFlowAtZero) {
  maxPumpClicksPerSecond = (powerLineFrequency == 50 || powerLineFrequency == 60) ? powerLineFrequency : 0;
  flowPerClickAtZeroBar = pumpFlowAtZero;
  frequencyMultiplier = maxPumpClicksPerSecond > 0 ? 60.f / maxPumpClicksPerSecond : 0.f;
  pressureController.reset();
}

void resetPumpPressureControl(void) {
  pressureController.reset();
}

// Sets the pump output based on a couple input params:
// - live system pressure
// - expected target
// - flow
// - pressure direction
void setPumpPressure(const float targetPressure, const float flowRestriction, const SensorState &currentState) {
  const float fullFlow = getPumpFlowPerClick(currentState.smoothedPressure) * maxPumpClicksPerSecond;
  if (fullFlow <= 0.f || !isPumpPressureValid(currentState.pressure) ||
      !std::isfinite(targetPressure) || targetPressure <= 0.f || !std::isfinite(flowRestriction) ||
      !std::isfinite(currentState.pressureChangeSpeed) ||
      !std::isfinite(currentState.smoothedPumpFlow) || currentState.smoothedPumpFlow < 0.f) {
    setPumpOff();
    return;
  }
  const float maxPumpPct = flowRestriction <= 0.f ? 1.f : fminf(flowRestriction / fullFlow, 1.f);
  const float basePumpPct = fminf(currentState.smoothedPumpFlow / fullFlow, 1.f);
  const float pumpPct = pressureController.update(
    PressureControllerInput{
      .targetPressure = fminf(targetPressure, MAX_BREW_PRESSURE_BAR),
      .currentPressure = currentState.controlPressure(),
      .pressureChangeSpeed = currentState.pressureChangeSpeed,
      .basePumpPct = basePumpPct,
      .maxPumpPct = maxPumpPct
    },
    millis()
  );
  commandPump(static_cast<uint8_t>(pumpPct * PUMP_RANGE));
}

void setPumpOff(void) {
  pressureController.reset();
  commandPump(0);
}

void setPumpFullOn(void) {
  setPumpToRawValue(PUMP_RANGE);
}

void setPumpToRawValue(const uint8_t val) {
  // Open-loop commands must not carry a previous pressure integral into the next phase.
  pressureController.reset();
  commandPump(val);
}

void pumpStopAfter(const uint8_t val) {
  pump.stopAfter(val);
}

long getAndResetClickCounter(void) {
#if defined(ARDUINO_ARCH_STM32)
  // The zero-cross interrupt increments the same counter.
  const uint32_t mask = __get_PRIMASK();
  __disable_irq();
#endif
  long counter = pump.getCounter();
  pump.resetCounter();
#if defined(ARDUINO_ARCH_STM32)
  __set_PRIMASK(mask);
#endif
  return counter;
}

int getCPS(void) {
  watchdogReload();
  unsigned int cps = pump.cps();
  watchdogReload();
  if (cps > 80u) {
    pump.setDivider(2);
    pump.initTimer(cps > 110u ? 5000u : 6000u, TIM9);
  }
  else {
    pump.initTimer(cps > 55u ? 5000u : 6000u, TIM9);
  }
  return cps;
}

void pumpPhaseShift(void) {
  pump.shiftDividerCounter();
}

// Models the flow per click, follows a compromise between the schematic and recorded findings
// plotted: https://www.desmos.com/calculator/eqynzclagu
float getPumpFlowPerClick(const float pressure) {
  if (!std::isfinite(pressure)) return 0.f;
  const float p = pressure < 0.01f ? 0.01f : pressure;
  // Same fitted curve, with the reciprocal term folded into the polynomial.
  const float loss = 0.045f + p * (0.024f + p * (0.0015f - p * (0.000685f - 0.000045f * p)));
  const float volume = (flowPerClickAtZeroBar - loss) * frequencyMultiplier;
  return std::isfinite(volume) && volume > 0.0001f ? volume : 0.f;
}

bool isPumpPressureValid(float pressure) {
  return getPumpFlowPerClick(pressure) > 0.f;
}

// Follows the schematic from https://www.cemegroup.com/solenoid-pump/e5-60 modified to per-click
float getPumpFlow(const float cps, const float pressure) {
  return std::isfinite(cps) && cps > 0.f ? cps * getPumpFlowPerClick(pressure) : 0.f;
}

// Currently there is no compensation for pressure measured at the puck, resulting in incorrect estimates
float getClicksPerSecondForFlow(const float flow, const float pressure) {
  if (!std::isfinite(flow) || flow <= 0.f) return 0.f;
  float flowPerClick = getPumpFlowPerClick(pressure);
  if (flowPerClick <= 0.f) return 0.f;
  float cps = flow / flowPerClick;
  return fminf(cps, (float)maxPumpClicksPerSecond);
}

// Calculates pump percentage for the requested flow and updates the pump raw value
void setPumpFlow(const float targetFlow, const float pressureRestriction, const SensorState &currentState) {
  if (!isPumpPressureValid(currentState.pressure) || !isPumpPressureValid(currentState.smoothedPressure) ||
      !std::isfinite(targetFlow) || targetFlow <= 0.f || !std::isfinite(pressureRestriction)) {
    setPumpOff();
    return;
  }
  // Manual flow and phases without a lower restriction still need to back
  // off before the pump model runs out of usable flow.
  const float cap = pressureRestriction > 0.f ? fminf(pressureRestriction, MAX_BREW_PRESSURE_BAR)
                                              : MAX_BREW_PRESSURE_BAR;
  if (currentState.controlPressure() > cap * 0.5f) {
    setPumpPressure(cap, targetFlow, currentState);
  }
  else {
    float pumpPct = getClicksPerSecondForFlow(targetFlow, currentState.smoothedPressure) / (float)maxPumpClicksPerSecond;
    setPumpToRawValue(pumpPct * PUMP_RANGE);
  }
}
