/* 09:32 15/03/2023 - change triggering comment */
#include <cmath>
#if defined(DEBUG_ENABLED)
  #include "dbg.h"
#endif
#include "gaggiuino.h"

SimpleKalmanFilter smoothPressure(0.6f, 0.6f, 0.1f);
SimpleKalmanFilter smoothPumpFlow(0.1f, 0.1f, 0.01f);
InactivityTracker inactivityTracker(MACHINE_STANDBY_TIMEOUT_MS);
Profile profile;
PhaseProfiler phaseProfiler{profile};
int preInfusionFinishedPhaseIdx = 0;
PredictiveWeight predictiveWeight;
SensorState currentState{};
SystemState systemState{};
OPERATION_MODES selectedOperationalMode;
eepromValues_t runningCfg;
BoilerFill boilerFill;
PreinfusionStart preinfusionStart;
PressureRecovery pressureRecovery;
IdlePressureRelease pressureRelease;
Backflush backflush;
SwitchTimer steamTimer;
SwitchTimer waterTimer;
SwitchTimer switchesOffTimer;

uint32_t bootTime, pressureTimer, brewingTimer, flowTimer;
bool brewActive = false;
bool manualFlowReceived = false;
bool pressureReady = false;
bool displayConfigured = false;
bool pageReady = false;
float rawTemperature = NAN;
uint32_t temperatureFrame = 0;
temperature_log::Trace temperatureTrace;
const char* temperatureFault = nullptr;
const char* releaseRequired = nullptr;

#ifdef TOF_VL53L0X
TOF tof;
#endif
#if defined(LED_NCP5623) || defined(LED_PCA9632)
LED led;
#endif

static void stopPumpAndHeat() {
  setPumpOff();
  setSteamValveRelayOff();
  setSteamBoilerRelayOff();
  temperatureControlForceOff();
}

static void stopOutputs() {
  stopPumpAndHeat();
  closeValve();
}

static void sensorReadSwitches() {
  currentState.brewSwitchState = brewState();
  currentState.steamSwitchState = steamState();
  currentState.hotWaterSwitchState = waterPinState() ||
    (currentState.brewSwitchState && currentState.steamSwitchState);
}

static bool anySwitchOn() {
  return currentState.brewSwitchState || currentState.steamSwitchState || currentState.hotWaterSwitchState;
}

// Settle the incomplete flow interval on release. Maintenance uses
// the same pump counter and must not contribute to a shot.
static void finishFlowWindow() {
  if (selectedOperationalMode == OPERATION_MODES::OPMODE_descale ||
      selectedOperationalMode == OPERATION_MODES::OPMODE_flush) return;
  predictiveWeight.addPulses(getAndResetClickCounter(), currentState.smoothedPressure);
  predictiveWeight.settleVolume(currentState);
}

static void endBrew() {
  finishFlowWindow();
  brewActive = false;
  lcdResetManualFlow();
  currentState.pumpFlow = currentState.smoothedPumpFlow = 0.f;
  currentState.weightFlow = currentState.smoothedWeightFlow = 0.f;
  temperatureControlReset();
  if (lcdReady() && (lcdCurrentPageId == NextionPage::BrewGraph || lcdCurrentPageId == NextionPage::BrewManual)) {
    lcdSetWeight(currentState.shotWeight);
    lcdSetFlow(0);
  }
  lcdBrewTimerStop();
}

// Never resume an interrupted operation just because a sensor recovered.
static void stopOperation(const char* reason) {
  stopOutputs();
  pressureRelease.suspend(millis());
  boilerFill.cancel();
  systemState.boilerFillActive = false;
  if (brewActive) endBrew();
  if (anySwitchOn()) releaseRequired = temperatureFault ? temperatureFault : reason;
  if (lcdReady()) {
    lcdTargetState((int)HEATING::MODE_brew);
    if (reason && *reason) lcdShowPopup(reason, reason == temperatureFault ? lcd::Notice::Temperature : lcd::Notice::Status);
  }
}

void setup() {
  pinInit();
  stopOutputs();
  LOG_INIT();
  LOG_INFO("Gaggiuino (fw: %s) booting", AUTO_VERSION);
  lcdInit();
#ifdef DEBUG_ENABLED
  dbgInit();
#endif
  eepromInit();
  runningCfg = eepromGetCurrentValues();
  cpsInit(runningCfg);
  pumpInit(runningCfg.powerLineFrequency, runningCfg.pumpFlowAtZero);
  thermocoupleInit();
  temperatureControlInit();
  pressureReady = adsInit(currentState.pressure);
  pressureTimer = millis();
  if (pressureReady) pressureRecovery.checkStartupPressure(currentState.pressure, currentState.smoothedPressure);
#ifdef TOF_VL53L0X
  tof.init(currentState);
#endif
#if defined(LED_NCP5623) || defined(LED_PCA9632)
  led.begin();
#endif
  bootTime = millis();
  inactivityTracker.reset(bootTime);
  iwdcInit();
}

// Keep sampling through I²C interruptions without filtering failed transfers.
static const char* readSensors(uint32_t now, PressureUpdate& update) {
  // Catch a stalled control loop before replacing its old timestamps.
  const bool missedDeadline = now - currentState.temperatureSampleMs >= SENSOR_STALE_MS;
  if (missedDeadline) stopOutputs();
  const bool sampled = now - currentState.temperatureSampleMs >= GET_KTYPE_READ_EVERY;
  if (sampled) {
    temperatureFrame = thermocoupleFrame();
    rawTemperature = temperature_log::celsius(temperatureFrame);
    currentState.temperatureSampleMs = now;
  }
  currentState.temperature = rawTemperature - runningCfg.offsetTemp;
  currentState.waterTemperature = currentState.temperature;
  const bool failed = !isRawTemperatureValid(rawTemperature) || currentState.temperature <= 0.f;
  if (failed && !temperatureFault)
    temperatureFault = temperature_log::message(temperatureFrame, rawTemperature, MAX_SENSOR_TEMP);
  if (sampled || failed) {
    // Record the commands in effect when we sampled, before switching off.
    const uint8_t switches = currentState.brewSwitchState | (currentState.steamSwitchState << 1) |
      (currentState.hotWaterSwitchState << 2);
    temperatureTrace.record({now, temperatureFrame, runningCfg.offsetTemp, runningCfg.steamSetPoint,
      ACTIVE_PROFILE(runningCfg).setpoint, switches, uint8_t(digitalRead(relayPin)), pumpCommand()},
      failed ? temperatureFault : nullptr);
  }
  if (failed) return temperatureFault;

  static uint32_t lastAttempt;
  uint32_t elapsed = now - pressureTimer;
  if (!pressureReady) {
    stopOutputs();
    // Keep the original diagnostic visible while a switch is held.
    if (!anySwitchOn() && elapsed >= pressureRetryDelayMs()) {
      pressureRecovery.begin(boilerFill.paused());
      pressureReady = adsInit(currentState.pressure);
      // Reinitialization may wait for a conversion. Count recovery only
      // from its completion and discard the pre-fault filter history.
      pressureTimer = millis();
      if (pressureReady) {
        smoothPressure = SimpleKalmanFilter(0.6f, 0.6f, 0.1f);
        elapsed = 0;
        update = PressureUpdate::FRESH;
      }
    }
  } else if (elapsed >= PRESSURE_SAMPLE_MS &&
             (!pressureTransportFailed() || now - lastAttempt >= PRESSURE_SAMPLE_MS)) {
    lastAttempt = now;
    const bool alreadyReported = pressureTransportFailed();
    const char* recovered;
    pressureReady = getPressure(currentState.pressure, &recovered);
    if (pressureReady) {
      if (recovered && !alreadyReported) lcdShowPopup(recovered, lcd::Notice::Pressure);
      pressureTimer = now;
      update = PressureUpdate::FRESH;
    } else if (pressureTransportFailed()) {
      // Keep the last measurement and timestamp. Never filter a failed transfer.
      pressureReady = true;
      if (!alreadyReported) lcdShowPopup(pressureFault(), lcd::Notice::Pressure);
    }
  }
  if (!pressureReady) {
    if (pressureFaultRetryable() && (!missedDeadline || boilerFill.paused()))
      update = PressureUpdate::RETRYABLE_FAULT;
    return pressureFault();
  }
  if (update == PressureUpdate::FRESH) {
    const float previous = currentState.smoothedPressure;
    currentState.smoothedPressure = smoothPressure.updateEstimate(currentState.pressure);
    if (!systemState.startupInitFinished) boilerFill.observe(previous, currentState.smoothedPressure);
    currentState.pressureChangeSpeed = elapsed ? (currentState.smoothedPressure - previous) * 1000.f / elapsed : 0.f;
  }
  if (!systemState.startupInitFinished &&
      !pressureRecovery.checkStartupPressure(currentState.pressure, currentState.smoothedPressure))
    return "PRESSURE LIMIT";
  if (currentState.pressure >= PRESSURE_CUTOFF_BAR || currentState.smoothedPressure >= PRESSURE_CUTOFF_BAR)
    return "PRESSURE LIMIT";

#ifdef TOF_VL53L0X
  if (!currentState.tofReady || (currentState.waterLvl = tof.readLvl()) < MIN_WATER_LVL)
    return "Fill the water tank!";
#endif
  if ((missedDeadline && (brewActive || systemState.boilerFillActive || anySwitchOn())) ||
      millis() - currentState.temperatureSampleMs >= SENSOR_STALE_MS) return "SENSOR TIMEOUT";
  return nullptr;
}

static void calculateWeightAndFlow(uint32_t now, bool manual) {
  const uint32_t elapsed = now - flowTimer;
  // Collect on each pressure sample, and at the flow boundary even during
  // I²C retries. Never apply the last pressure to the entire 50 ms window.
  if (pressureTimer == now || elapsed >= REFRESH_FLOW_EVERY)
    predictiveWeight.addPulses(getAndResetClickCounter(), currentState.smoothedPressure);
  if (elapsed < REFRESH_FLOW_EVERY) {
    if (!manual && phaseProfiler.getCurrentPhase().getIndex() < preInfusionFinishedPhaseIdx)
      predictiveWeight.observePressure(currentState);
    return;
  }
  flowTimer = now;
  const float seconds = elapsed / 1000.f;
  const auto pulses = predictiveWeight.takePulses();
  currentState.pumpClicks = pulses.clicks / seconds;
  currentState.pumpFlow = pulses.volumeMl / seconds;
  currentState.smoothedPumpFlow = smoothPumpFlow.updateEstimate(currentState.pumpFlow);
  currentState.pumpFlowChangeSpeed = predictiveWeight.flowChangeSpeed(currentState.smoothedPumpFlow, pulses.clicks, elapsed);

  predictiveWeight.update(currentState, phaseProfiler.getCurrentPhase(), runningCfg, manual);
  predictiveWeight.settleVolume(currentState);
}

static void lcdRefresh(uint32_t now) {
  static uint32_t previous;
  if (now - previous < REFRESH_SCREEN_EVERY) return;
  previous = now;
  lcdSetUpTime((now - bootTime) / 1000);
  lcdSetPressure(fmaxf(currentState.smoothedPressure * 10.f, 0.f));
  const uint16_t degrees = static_cast<uint16_t>(currentState.temperature);
  lcdSetTemperature(degrees);
  if (lcdCurrentPageId == NextionPage::Home || lcdCurrentPageId == NextionPage::BrewGraph ||
      lcdCurrentPageId == NextionPage::BrewManual) {
    lcdSetTemperatureDecimal((currentState.temperature - degrees) * 10.f);
  }
  if (lcdCurrentPageId == NextionPage::BrewGraph || lcdCurrentPageId == NextionPage::BrewManual) {
    lcdSetWeight(currentState.shotWeight);
    lcdSetFlow(currentState.smoothedPumpFlow * 10.f);
  }
#ifdef TOF_VL53L0X
  if (lcdCurrentPageId == NextionPage::Home) lcdSetTankWaterLvl(currentState.waterLvl);
#endif
#ifdef DEBUG_ENABLED
  lcdShowDebug(readTempSensor(), pressureReady && !pressureTransportFailed());
#endif
  if (brewActive) {
    lcdSetBrewTimer((now - brewingTimer) / 1000);
    lcdBrewTimerStart();
  } else {
    lcdBrewTimerStop();
  }
}

static void updateProfilerPhases(void) {
  float shotTarget = -1.f;

  if (ACTIVE_PROFILE(runningCfg).stopOnWeightState) {
    shotTarget = (ACTIVE_PROFILE(runningCfg).shotStopOnCustomWeight < 1.f)
      ? ACTIVE_PROFILE(runningCfg).shotDose * ACTIVE_PROFILE(runningCfg).shotPreset
      : ACTIVE_PROFILE(runningCfg).shotStopOnCustomWeight;
  }

  profile.globalStopConditions = GlobalStopConditions{ .time=MAX_EXTRACTION_MS, .weight=shotTarget };

  profile.clear();

  // Optional basket prefill at 7 mL/s
  if (runningCfg.basketPrefill) {
    addFillBasketPhase(7.f);
  }

  // Setup pre-infusion if needed
  if (ACTIVE_PROFILE(runningCfg).preinfusionState) {
    addPreinfusionPhases();
  }

  // Optional soak
  if (ACTIVE_PROFILE(runningCfg).soakState) {
    addSoakPhase();
  }
  preInfusionFinishedPhaseIdx = profile.phaseCount();

  addMainExtractionPhasesAndRamp();
}

void addPreinfusionPhases() {
  if (ACTIVE_PROFILE(runningCfg).preinfusionFlowState) { // flow based PI enabled
    float isPressureAbove = ACTIVE_PROFILE(runningCfg).preinfusionPressureAbove ? ACTIVE_PROFILE(runningCfg).preinfusionFlowPressureTarget : -1.f;
    float isWeightAbove = ACTIVE_PROFILE(runningCfg).preinfusionWeightAbove > 0.f ? ACTIVE_PROFILE(runningCfg).preinfusionWeightAbove : -1.f;
    float isWaterPumped = ACTIVE_PROFILE(runningCfg).preinfusionFilled > 0.f ? ACTIVE_PROFILE(runningCfg).preinfusionFilled : -1.f;

    addFlowPhase(Transition{ ACTIVE_PROFILE(runningCfg).preinfusionFlowVol }, ACTIVE_PROFILE(runningCfg).preinfusionFlowPressureTarget, ACTIVE_PROFILE(runningCfg).preinfusionFlowTime * 1000, isPressureAbove, -1, isWeightAbove, isWaterPumped);
  }
  else { // pressure based PI enabled
    // For now handling phase switching on restrictions here but as this grow will have to deal with it otherwise.
    float isPressureAbove = ACTIVE_PROFILE(runningCfg).preinfusionPressureAbove ? ACTIVE_PROFILE(runningCfg).preinfusionBar : -1.f;
    float isWeightAbove = ACTIVE_PROFILE(runningCfg).preinfusionWeightAbove > 0.f ? ACTIVE_PROFILE(runningCfg).preinfusionWeightAbove : -1.f;
    float isWaterPumped = ACTIVE_PROFILE(runningCfg).preinfusionFilled > 0.f ? ACTIVE_PROFILE(runningCfg).preinfusionFilled : -1.f;

    addPressurePhase(Transition{ ACTIVE_PROFILE(runningCfg).preinfusionBar }, ACTIVE_PROFILE(runningCfg).preinfusionPressureFlowTarget, ACTIVE_PROFILE(runningCfg).preinfusionSec * 1000, isPressureAbove, -1, isWeightAbove, isWaterPumped);
  }
}

void addSoakPhase() {
    uint16_t phaseSoak = ACTIVE_PROFILE(runningCfg).preinfusionFlowState ? ACTIVE_PROFILE(runningCfg).soakTimeFlow : ACTIVE_PROFILE(runningCfg).soakTimePressure;
    float maintainFlow = ACTIVE_PROFILE(runningCfg).soakKeepFlow > 0.f ? ACTIVE_PROFILE(runningCfg).soakKeepFlow : -1.f;
    float maintainPressure = ACTIVE_PROFILE(runningCfg).soakKeepPressure > 0.f ? ACTIVE_PROFILE(runningCfg).soakKeepPressure : -1.f;
    float isPressureBelow = ACTIVE_PROFILE(runningCfg).soakBelowPressure > 0.f ? ACTIVE_PROFILE(runningCfg).soakBelowPressure : -1.f;
    float isPressureAbove = ACTIVE_PROFILE(runningCfg).soakAbovePressure > 0.f ? ACTIVE_PROFILE(runningCfg).soakAbovePressure : -1.f;
    float isWeightAbove = ACTIVE_PROFILE(runningCfg).soakAboveWeight > 0.f ? ACTIVE_PROFILE(runningCfg).soakAboveWeight : -1.f;

    if (maintainPressure > 0.f)
      addPressurePhase(Transition{maintainPressure}, (maintainFlow > 0.f ? maintainFlow : 2.5f), phaseSoak * 1000, isPressureAbove, isPressureBelow, isWeightAbove, -1);
    else if(maintainFlow > 0.f)
      addFlowPhase(Transition{maintainFlow},  -1, phaseSoak * 1000, isPressureAbove, isPressureBelow, isWeightAbove, -1);
    else
      addPressurePhase(Transition{maintainPressure}, maintainFlow, phaseSoak * 1000, isPressureAbove, isPressureBelow, isWeightAbove, -1);
}

void addMainExtractionPhasesAndRamp() {
  const size_t rampPhaseIndex = profile.phaseCount();

  if (ACTIVE_PROFILE(runningCfg).profilingState) {
    if (ACTIVE_PROFILE(runningCfg).tpState) {
      // ----------------- Transition Profile ----------------- //
      if (ACTIVE_PROFILE(runningCfg).tpType) { // flow based profiling enabled
        /* Setting the phase specific restrictions */
        /* ------------------------------------------ */
        float fpStart = ACTIVE_PROFILE(runningCfg).tfProfileStart;
        float fpEnd = ACTIVE_PROFILE(runningCfg).tfProfileEnd;
        const int32_t fpHold = ACTIVE_PROFILE(runningCfg).tfProfileHold * 1000;
        float holdLimit = ACTIVE_PROFILE(runningCfg).tfProfileHoldLimit > 0.f ? ACTIVE_PROFILE(runningCfg).tfProfileHoldLimit : -1;
        TransitionCurve curve = (TransitionCurve)ACTIVE_PROFILE(runningCfg).tfProfileSlopeShape;
        const int32_t curveTime = ACTIVE_PROFILE(runningCfg).tfProfileSlope * 1000;
        /* ------------------------------------------ */

        if (fpStart > 0.f && fpHold > 0) {
          addFlowPhase(Transition{ fpStart }, holdLimit, fpHold, -1, -1, -1, -1);
        }
        // A disabled slope must not supply a target or cap to the preceding ramp.
        if (curveTime > 0) {
          addFlowPhase(Transition{ fpStart, fpEnd, curve, curveTime }, ACTIVE_PROFILE(runningCfg).tfProfilingPressureRestriction, curveTime, -1, -1, -1, -1);
        }
      }
      else { // pressure based profiling enabled
        /* Setting the phase specific restrictions */
        /* ------------------------------------------ */
        float ppStart = ACTIVE_PROFILE(runningCfg).tpProfilingStart;
        float ppEnd = ACTIVE_PROFILE(runningCfg).tpProfilingFinish;
        const int32_t ppHold = ACTIVE_PROFILE(runningCfg).tpProfilingHold * 1000;
        float holdLimit = ACTIVE_PROFILE(runningCfg).tpProfilingHoldLimit > 0.f ? ACTIVE_PROFILE(runningCfg).tpProfilingHoldLimit : -1;
        TransitionCurve curve = (TransitionCurve)ACTIVE_PROFILE(runningCfg).tpProfilingSlopeShape;
        const int32_t curveTime = ACTIVE_PROFILE(runningCfg).tpProfilingSlope * 1000;
        /* ------------------------------------------ */

        if (ppStart > 0.f && ppHold > 0) {
          addPressurePhase(Transition{ ppStart }, holdLimit, ppHold, -1, -1, -1, -1);
        }
        if (curveTime > 0) {
          addPressurePhase(Transition{ ppStart, ppEnd, curve, curveTime }, ACTIVE_PROFILE(runningCfg).tpProfilingFlowRestriction, curveTime, -1, -1, -1, -1);
        }
      }
    }

    // ----------------- Main Profile ----------------- //
    if (ACTIVE_PROFILE(runningCfg).mfProfileState) { // flow based profiling enabled
      /* Setting the phase specific restrictions */
      /* ------------------------------------------ */
      float fpStart = ACTIVE_PROFILE(runningCfg).mfProfileStart;
      float fpEnd = ACTIVE_PROFILE(runningCfg).mfProfileEnd;
      TransitionCurve curve = (TransitionCurve)ACTIVE_PROFILE(runningCfg).mfProfileSlopeShape;
      const int32_t curveTime = ACTIVE_PROFILE(runningCfg).mfProfileSlope * 1000;

      /* ------------------------------------------ */
      addFlowPhase(Transition(fpStart, fpEnd, curve, curveTime), ACTIVE_PROFILE(runningCfg).mfProfilingPressureRestriction, -1, -1, -1, -1, -1);
    }
    else { // pressure based profiling enabled
      /* Setting the phase specific restrictions */
      /* ------------------------------------------ */
      float ppStart = ACTIVE_PROFILE(runningCfg).mpProfilingStart;
      float ppEnd = ACTIVE_PROFILE(runningCfg).mpProfilingFinish;
      TransitionCurve curve = (TransitionCurve)ACTIVE_PROFILE(runningCfg).mpProfilingSlopeShape;
      const int32_t curveTime = ACTIVE_PROFILE(runningCfg).mpProfilingSlope * 1000;
      /* ------------------------------------------ */
      addPressurePhase(Transition(ppStart, ppEnd, curve, curveTime), ACTIVE_PROFILE(runningCfg).mpProfilingFlowRestriction, -1, -1, -1, -1, -1);
    }
  } else { // Shot profiling disabled. Default to 9 bars
    addPressurePhase(Transition(9.f), -1, -1, -1, -1, -1, -1);
  }

  insertRampPhaseIfNeeded(rampPhaseIndex);
}

// ------------ Insert a ramp phase in the rampPhaseIndex position ------------ //
void insertRampPhaseIfNeeded(size_t rampPhaseIndex) {
  uint16_t rampTime = ACTIVE_PROFILE(runningCfg).preinfusionRamp;
  TransitionCurve rampCurve = (TransitionCurve)ACTIVE_PROFILE(runningCfg).preinfusionRampSlope;

  if (rampPhaseIndex <= 0 || rampTime <= 0 || rampCurve == TransitionCurve::INSTANT) { // No ramp needed
    return;
  }

  // Get the phase currently in rampPhaseIndex - this is the phase we want to ramp to
  Phase targetPhase = profile.phases[rampPhaseIndex];
  float targetValue = targetPhase.target.isInstant() ? targetPhase.target.end : targetPhase.target.start;

  if (targetValue <= 0) { // No ramp needed, next phase will perform a ramp.
    return;
  }

  profile.insertPhase(Phase {
    .type           = targetPhase.type,
    .target         = Transition(targetValue, rampCurve, rampTime * 1000),
    .restriction    = targetPhase.restriction,
    .stopConditions = PhaseStopConditions{ .time=rampTime * 1000 }
  }, rampPhaseIndex);
}

void addFillBasketPhase(float flowRate) {
  addFlowPhase(Transition(flowRate), -1, 5000, 0.1f, -1, -1, -1);
}

void addPressurePhase(Transition pressure, float flowRestriction, int timeMs, float pressureAbove, float pressureBelow, float shotWeight, float isWaterPumped) {
  addPhase(PHASE_TYPE::PHASE_TYPE_PRESSURE, pressure, flowRestriction, timeMs, pressureAbove, pressureBelow, shotWeight, isWaterPumped);
}

void addFlowPhase(Transition flow, float pressureRestriction, int timeMs, float pressureAbove, float pressureBelow, float shotWeight, float isWaterPumped) {
  addPhase(PHASE_TYPE::PHASE_TYPE_FLOW, flow, pressureRestriction, timeMs, pressureAbove, pressureBelow, shotWeight, isWaterPumped);
}

void addPhase(PHASE_TYPE type, Transition target, float restriction, int timeMs, float pressureAbove, float pressureBelow, float shotWeight, float isWaterPumped) {
  profile.addPhase(Phase {
    .type           = type,
    .target         = target,
    .restriction    = restriction,
    .stopConditions = PhaseStopConditions{ .time=timeMs, .pressureAbove=pressureAbove, .pressureBelow=pressureBelow, .weight=shotWeight, .waterPumpedInPhase=isWaterPumped }
  });
}

static void cpsInit(eepromValues_t &eepromValues) {
  int cps = getCPS();
  if (cps > 110) { // double 60 Hz
    eepromValues.powerLineFrequency = 60u;
  } else if (cps > 80) { // double 50 Hz
    eepromValues.powerLineFrequency = 50u;
  } else if (cps > 55) { // 60 Hz
    eepromValues.powerLineFrequency = 60u;
  } else if (cps > 0) { // 50 Hz
    eepromValues.powerLineFrequency = 50u;
  }
}

// Configuration reads can block on a disconnected display. Only perform them
// at rest with outputs off. Keep the current profile fixed throughout a shot.
static bool beginSettingsRead() {
  if (!displayConfigured || anySwitchOn() || systemState.boilerFillActive || brewActive) return false;
  stopOutputs();
  return true;
}

static void applySettings(const eepromValues_t& settings) {
  const uint16_t frequency = runningCfg.powerLineFrequency; // measured at boot
  runningCfg = settings;
  runningCfg.powerLineFrequency = frequency;
  pumpInit(frequency, runningCfg.pumpFlowAtZero);
  updateProfilerPhases();
}

static bool pageValuesRefresh() {
  if (!beginSettingsRead()) return false;
  auto candidate = runningCfg;
  const auto page = lcdLastCurrentPageId == NextionPage::KeyboardNumeric ? lcdCurrentPageId : lcdLastCurrentPageId;
  if (!lcdFetchPage(candidate, page, candidate.activeProfile)) return false;
  const int selected = lcdGetSelectedOperationalMode();
  if (selected < 0 || selected > (int)OPERATION_MODES::OPMODE_pressureBasedPreinfusionAndFlowProfile)
    return false;

  selectedOperationalMode = static_cast<OPERATION_MODES>(selected);
  // Mode 9 is the HMI echo of targetState. Only the switch may request steam.
  if (selectedOperationalMode == OPERATION_MODES::OPMODE_steam) {
    selectedOperationalMode = OPERATION_MODES::OPMODE_straight9Bar;
    lcdTargetState((int)HEATING::MODE_brew);
  }
  applySettings(candidate);
  lcdLastCurrentPageId = lcdCurrentPageId;
  return true;
}

static void updateDisplaySettings() {
  static bool highlightPending = false;
  if (!lcdReady()) {
    displayConfigured = pageReady = false;
    return;
  }
  if (!displayConfigured) {
    stopOutputs();
    lcdUploadCfg(runningCfg);
    displayConfigured = true;
    highlightPending = true;
  }
  if (anySwitchOn() || systemState.boilerFillActive || brewActive) return;
  if (highlightPending && systemState.startupInitFinished && lcdCurrentPageId == NextionPage::Home) {
    lcdHighlightProfile(runningCfg.activeProfile);
    highlightPending = false;
  }
  static uint32_t lastFailure;
  if (!pageReady && lastFailure && millis() - lastFailure < 1000) return;
  if (!pageReady || lcdCurrentPageId != lcdLastCurrentPageId) {
    pageReady = pageValuesRefresh();
    if (!pageReady) {
      lastFailure = millis();
      lcdShowPopup("CHECK LCD SETTINGS");
    }
  }
}

void lcdSaveSettingsTrigger() {
  if (!beginSettingsRead()) return;
  const auto page = lcdCurrentPageId;
  auto candidate = runningCfg;
  if (!lcdFetchPage(candidate, page, candidate.activeProfile) || !saveSettingsPage(page, candidate))
    return lcdShowPopup("Settings not saved", lcd::Notice::Settings);
  applySettings(candidate);
  lcdShowPopup("Update successful!", lcd::Notice::Settings);
}

void lcdSaveProfileTrigger() {
  if (!beginSettingsRead()) return;
  auto stored = eepromGetCurrentValues();
  if (!lcdFetchCurrentProfile(stored) || !eepromSaveIfChanged(stored)) return lcdShowPopup("Profile not saved", lcd::Notice::Settings);
  runningCfg.activeProfile = stored.activeProfile;
  ACTIVE_PROFILE(runningCfg) = ACTIVE_PROFILE(stored);
  updateProfilerPhases();
  lcdShowPopup("Update successful!", lcd::Notice::Settings);
}

void lcdResetSettingsTrigger() {
  if (!beginSettingsRead()) return;
  const auto defaults = eepromGetDefaultValues();
  if (!eepromWrite(defaults)) return lcdShowPopup("Reset failed", lcd::Notice::Settings);
  applySettings(defaults);
  lcdUploadCfg(runningCfg);
  lcdShowPopup("Update successful!", lcd::Notice::Settings);
}

static void switchProfile(bool loadDefaults) {
  if (!beginSettingsRead()) return;
  uint8_t index;
  if (!lcdGetSelectedProfile(index)) return lcdShowPopup("Invalid profile");
  auto stored = loadDefaults ? eepromGetDefaultValues() : eepromGetCurrentValues();
  bool saved = true;
  if (!loadDefaults && stored.activeProfile != index) {
    // Remember the slot without committing unrelated edits in runningCfg.
    stored.activeProfile = index;
    saved = eepromSaveIfChanged(stored);
  }
  runningCfg.activeProfile = index;
  runningCfg.profiles[index] = stored.profiles[index];
  updateProfilerPhases();
  lcdUploadProfile(runningCfg);
  if (!saved) return lcdShowPopup("Choice not saved", lcd::Notice::Settings);
  lcdShowPopup("Profile loaded!");
}

void lcdLoadDefaultProfileTrigger() {
  switchProfile(true);
}

void lcdQuickProfileSwitch() {
  switchProfile(false);
}

void lcdRefreshElementsTrigger() {
  if (!beginSettingsRead()) return;
  if (!lcdSwitchMode(runningCfg)) return lcdShowPopup("Invalid setting");
  uploadPageCfg(runningCfg, systemState);
  updateProfilerPhases();
}

void lcdScalesTareTrigger() {
  if (!brewActive) {
    predictiveWeight.reset();
  } else if (selectedOperationalMode != OPERATION_MODES::OPMODE_descale &&
             selectedOperationalMode != OPERATION_MODES::OPMODE_flush) {
    predictiveWeight.captureBeforeTare(getAndResetClickCounter(), currentState.smoothedPressure);
  }
  predictiveWeight.tare(currentState);
}

void lcdBrewGraphScalesTareTrigger() {
  lcdScalesTareTrigger();
  predictiveWeight.forceStart();
}

void lcdHomeScreenScalesTrigger() {
  // No hardware scales.
}

static void startBrew(uint32_t now) {
  brewingTimer = flowTimer = now;
  manualFlowReceived = false;
  lcdResetManualFlow();
  backflush = Backflush{};
  getAndResetClickCounter();
  smoothPumpFlow = SimpleKalmanFilter(0.1f, 0.1f, 0.01f);
  currentState.pumpFlow = currentState.smoothedPumpFlow = 0.f;
  currentState.pumpFlowChangeSpeed = currentState.pumpClicks = 0.f;
  currentState.waterPumped = 0.f;
  lcdScalesTareTrigger();
  brewActive = true;
  resetPumpPressureControl();
  temperatureControlReset();
  preinfusionStart.reset(ACTIVE_PROFILE(runningCfg));
  phaseProfiler.reset();
  lcdWakeUp();
  lcdWarmupStateStop();
}

static void runBrew(uint32_t now) {
  const bool descale = selectedOperationalMode == OPERATION_MODES::OPMODE_descale;
  const bool flush = selectedOperationalMode == OPERATION_MODES::OPMODE_flush;
  const bool manual = selectedOperationalMode == OPERATION_MODES::OPMODE_manual;
  // Leaving a maintenance or manual page cannot hand a live pump to a
  // different program. The normal brew graph is allowed during profiling.
  if (descale != (lcdCurrentPageId == NextionPage::Descale) ||
      flush != (lcdCurrentPageId == NextionPage::Flush) ||
      manual != (lcdCurrentPageId == NextionPage::BrewManual)) {
    return stopOperation("RELEASE BREW SWITCH");
  }
  if (!brewActive) startBrew(now);
  const uint32_t elapsed = now - brewingTimer;
  if (descale || flush) {
    const auto step = descale ? descaleStep(elapsed) : backflush.update(elapsed, currentState.smoothedPressure);
    if (step.stopReason) {
      stopOperation(step.stopReason);
      if (descale) lcdSetDescaleCycle(step.progress);
      return;
    }
    return applyMaintenanceStep(step, descale);
  }
  if (elapsed >= MAX_EXTRACTION_MS) return stopOperation("SHOT TIMEOUT");
  if (!isPumpPressureValid(currentState.pressure) || !isPumpPressureValid(currentState.smoothedPressure))
    return stopOperation("PUMP PRESSURE LIMIT");

  if (!manual) {
    const auto start = preinfusionStart.update(elapsed, currentState.controlPressure());
    if (start == PreinfusionStart::State::FAILED) return stopOperation("PRESSURE NOT DOWN");
    if (start == PreinfusionStart::State::WAITING) {
      setPumpOff();
      openValve();
      return justDoCoffee(runningCfg, currentState, true);
    }
  }

  calculateWeightAndFlow(now, manual);
  if (manual) {
    int tenths;
    if (!lcdGetManualFlowVol(tenths)) {
      if (manualFlowReceived || elapsed >= 100) return stopOperation("CHECK MANUAL FLOW");
      stopOutputs();
      return;
    }
    manualFlowReceived = true;
    openValve();
    setPumpFlow(tenths / 10.f, 0.f, currentState);
  } else {
    phaseProfiler.updatePhase(elapsed, currentState);
    if (phaseProfiler.isFinished()) return stopOperation("");
    auto& phase = phaseProfiler.getCurrentPhase();
    openValve();
    if (phase.getType() == PHASE_TYPE::PHASE_TYPE_PRESSURE)
      setPumpPressure(phase.getTarget(), phase.getRestriction(), currentState);
    else
      setPumpFlow(phase.getTarget(), phase.getRestriction(), currentState);
  }
  justDoCoffee(runningCfg, currentState, true);
}

static void fillBoiler(uint32_t now) {
  const bool allowed = !anySwitchOn() && lcdCurrentPageId == NextionPage::Home;
  const auto state = boilerFill.update(now - bootTime, allowed, currentState.temperature);
  systemState.boilerFillActive = state == BoilerFill::State::FILLING;
  if (systemState.boilerFillActive) {
    temperatureControlForceOff();
    openValve();
    setPumpToRawValue(35);
    lcdShowPopup("Filling boiler!");
    return;
  }
  stopOutputs();
  systemState.startupInitFinished = state == BoilerFill::State::READY;
  if (systemState.startupInitFinished) pressureRelease.suspend(now);
  if (state == BoilerFill::State::FAILED) lcdShowPopup("CHECK BOILER FILL");
  else if (anySwitchOn()) lcdShowPopup("TURN SWITCHES OFF");
}

static void modeSelect(uint32_t now) {
  const bool maintenance = lcdCurrentPageId == NextionPage::Descale || lcdCurrentPageId == NextionPage::Flush;
  const auto release = pressureRelease.update(now, !anySwitchOn() && !maintenance, currentState.temperature,
                                               currentState.smoothedPressure);
  if (release == IdlePressureRelease::State::FAILED) return stopOperation("PRESSURE NOT DOWN");
  if (release == IdlePressureRelease::State::RELEASING) {
    stopPumpAndHeat();
    openValve();
    lcdShowPopup("Releasing pressure!");
    return;
  }

  if (currentState.hotWaterSwitchState || currentState.steamSwitchState) {
    if (brewActive || maintenance) return stopOperation("TURN SWITCHES OFF");
    if (currentState.hotWaterSwitchState) hotWaterMode(currentState);
    else steamCtrl(runningCfg, currentState);
    return;
  }
  if (currentState.brewSwitchState) return runBrew(now);

  if (brewActive) {
    stopOutputs();
    endBrew();
  }
  if (maintenance) return stopOutputs();
  setPumpOff();
  closeValve();
  justDoCoffee(runningCfg, currentState, false);
}

void loop() {
  watchdogReload();
  temperatureTrace.transmit(USART_DEBUG);
  sensorReadSwitches();
  lcdListen();
  if (lcdConsumeUserActivity()) inactivityTracker.noteActivity(millis());
  updateDisplaySettings();
  sensorReadSwitches();
  const uint32_t now = millis();
  const bool switched = anySwitchOn();
  // Contact bounce must not rearm a stopped shot. Turning off remains immediate.
  if (switchesOffTimer.expired(!switched, now, SWITCH_RELEASE_MS)) {
    releaseRequired = nullptr;
    temperatureFault = nullptr;
  }
  // Both switches request hot water. Releasing just one must never start
  // a fresh extraction or steam cycle with the other switch still held.
  if (waterTimer.active() && !currentState.hotWaterSwitchState && switched)
    releaseRequired = "TURN SWITCHES OFF";
  const bool steamExpired = steamTimer.expired(currentState.steamSwitchState, now, STEAM_TIMEOUT);
  const bool waterExpired = waterTimer.expired(currentState.hotWaterSwitchState, now, MAX_HOT_WATER_MS);
  PressureUpdate update = PressureUpdate::UNCHANGED;
  const char* error = pageReady ? readSensors(now, update) : "CHECK DISPLAY";
  const bool newPressure = update == PressureUpdate::FRESH;
  const bool recovering = pressureRecovery.waiting(pressureTimer, switched || error, newPressure);
  // Keep the original fill deadline through one ADC interruption. Switches,
  // leaving Home and unrelated faults still cancel the fill.
  if ((update == PressureUpdate::RETRYABLE_FAULT || (!error && recovering)) &&
      !switched && lcdCurrentPageId == NextionPage::Home && boilerFill.pauseForPressure(now - bootTime)) {
    stopOutputs();
    systemState.boilerFillActive = false;
    lcdShowPopup(error ? error : "PRESSURE CHECK");
    return;
  }
  if (error) return stopOperation(error);
  if (recovering) return stopOperation(switched ? "TURN SWITCHES OFF" : "PRESSURE CHECK");
  if (steamExpired) releaseRequired = "TURN STEAM OFF NOW!";
  if (waterExpired) releaseRequired = "HOT WATER TIMEOUT";
  if (releaseRequired) {
    stopOperation(releaseRequired);
    return lcdRefresh(now);
  }

  inactivityTracker.update(now, switched || systemState.boilerFillActive);
  systemState.standbyActive = inactivityTracker.isStandby();
  temperatureControlSetStandby(systemState.standbyActive);
  if (systemState.standbyActive) {
    stopOutputs();
    pressureRelease.suspend(now);
  }
  else if (!systemState.startupInitFinished) fillBoiler(now);
  else modeSelect(now);

  lcdRefresh(now);
#if defined(LED_NCP5623) || defined(LED_PCA9632)
  if (!runningCfg.ledState) led.setColor(0, 0, 0);
  else if (runningCfg.ledDisco && brewActive) led.setDisco(led.CLASSIC);
  else led.setColor(runningCfg.ledR, runningCfg.ledG, runningCfg.ledB);
#endif
}
