#include <unity.h>
#include "../../src/eeprom_data/default_profiles.h"
#include "../../src/functional/predictive_weight.h"
#include "../../src/peripherals/pump.h"

int preInfusionFinishedPhaseIdx = 0;

void test_predictive_weight_waits_for_valid_steady_flow() {
  eepromValues_t cfg{};
  Profile profile;
  profile.addPhase({PHASE_TYPE::PHASE_TYPE_PRESSURE, Transition(9.f), -1.f, {}});
  PhaseProfiler profiler(profile);
  CurrentPhase& phase = profiler.getCurrentPhase();
  SensorState sample{};
  sample.smoothedPressure = 9.f;
  PredictiveWeight estimate;
  estimate.update(sample, phase, cfg);
  TEST_ASSERT_FALSE(estimate.isOutputFlow());
  sample.smoothedPumpFlow = 2.f;
  estimate.update(sample, phase, cfg);
  TEST_ASSERT_FALSE(estimate.isOutputFlow());
  sample.pumpClicks = 38.f;
  estimate.update(sample, phase, cfg);
  TEST_ASSERT_FALSE(estimate.isOutputFlow());
  estimate.update(sample, phase, cfg);
  TEST_ASSERT_TRUE(estimate.isOutputFlow());

  estimate.reset();
  sample.smoothedPressure = NAN;
  estimate.update(sample, phase, cfg);
  TEST_ASSERT_FALSE(estimate.isOutputFlow());
  sample.smoothedPressure = 1.f;
  sample.waterPumped = 64.9f;
  estimate.update(sample, phase, cfg);
  TEST_ASSERT_FALSE(estimate.isOutputFlow());
  sample.waterPumped = 65.f;
  estimate.update(sample, phase, cfg);
  TEST_ASSERT_TRUE(estimate.isOutputFlow());
}

void test_predictive_weight_tracks_flow_preinfusion_into_pressure_soak() {
  eepromValues_t cfg{};
  auto& active = ACTIVE_PROFILE(cfg);
  active.preinfusionState = true;
  active.preinfusionFlowState = true;
  active.soakState = true;
  active.soakTimeFlow = 8;
  active.preinfusionFlowPressureTarget = 3.f;
  preInfusionFinishedPhaseIdx = 2;
  Profile profile;
  profile.addPhase({PHASE_TYPE::PHASE_TYPE_FLOW, Transition(3.f), 3.f, {.time = 5000}});
  profile.addPhase({PHASE_TYPE::PHASE_TYPE_PRESSURE, Transition(-1.f), -1.f, {.time = 8000}});
  PhaseProfiler profiler(profile);
  PredictiveWeight estimate;
  SensorState sample{};
  sample.smoothedPressure = 3.1f;
  estimate.update(sample, profiler.getCurrentPhase(), cfg);
  TEST_ASSERT_FALSE(estimate.isOutputFlow());
  profiler.updatePhase(5000, sample);
  sample.smoothedPressure = 1.9f;
  estimate.update(sample, profiler.getCurrentPhase(), cfg);
  TEST_ASSERT_TRUE(estimate.isOutputFlow());
  estimate.reset();
  estimate.update(sample, profiler.getCurrentPhase(), cfg);
  TEST_ASSERT_FALSE(estimate.isOutputFlow());
  preInfusionFinishedPhaseIdx = 0;
}

void test_manual_flow_is_independent_of_selected_profile() {
  eepromValues_t cfg{};
  auto& active = ACTIVE_PROFILE(cfg);
  active.preinfusionState = active.soakState = true;
  active.soakTimePressure = 8;
  active.preinfusionBar = 3.f;
  preInfusionFinishedPhaseIdx = 2;
  Profile profile;
  profile.addPhase({PHASE_TYPE::PHASE_TYPE_PRESSURE, Transition(3.f), -1.f, {}});
  PhaseProfiler profiler(profile);
  SensorState sample{};
  sample.smoothedPressure = 9.f;
  sample.smoothedPumpFlow = 2.f;
  sample.pumpClicks = 38.f;
  sample.pressureChangeSpeed = 8.f;
  PredictiveWeight estimate;
  estimate.update(sample, profiler.getCurrentPhase(), cfg);
  TEST_ASSERT_FALSE(estimate.isOutputFlow());
  estimate.update(sample, profiler.getCurrentPhase(), cfg, true);
  TEST_ASSERT_TRUE(estimate.isOutputFlow());
  preInfusionFinishedPhaseIdx = 0;
}

void test_preinfusion_peak_between_flow_samples_counts_only_after_pressure_drops() {
  auto cfg = getEepromDefaults();
  cfg.activeProfile = 3;
  const float cap = ACTIVE_PROFILE(cfg).preinfusionFlowPressureTarget;
  Profile profile;
  profile.addPhase({PHASE_TYPE::PHASE_TYPE_PRESSURE, Transition(-1.f), -1.f, {}});
  PhaseProfiler profiler(profile);
  preInfusionFinishedPhaseIdx = 1;
  SensorState sample{};
  sample.smoothedPressure = 0.5f;
  sample.pressure = cap;
  PredictiveWeight estimate;
  estimate.observePressure(sample);
  sample.pressure -= 0.5f; // A lagging filter alone is not a pressure drop.
  estimate.update(sample, profiler.getCurrentPhase(), cfg);
  TEST_ASSERT_FALSE(estimate.isOutputFlow());
  sample.pressure = cap - 1.1f;
  estimate.update(sample, profiler.getCurrentPhase(), cfg);
  TEST_ASSERT_TRUE(estimate.isOutputFlow());
  estimate.reset();
  estimate.update(sample, profiler.getCurrentPhase(), cfg);
  TEST_ASSERT_FALSE(estimate.isOutputFlow());
  preInfusionFinishedPhaseIdx = 0;
}

void test_predictive_weight_counts_each_pulse_once() {
  pumpInit(50, 0.2225f);
  SensorState sample{};
  sample.smoothedPressure = 9.f;
  const float mlPerClick = getPumpFlowPerClick(sample.smoothedPressure);
  PredictiveWeight estimate;
  estimate.accumulate(sample, mlPerClick);
  TEST_ASSERT_EQUAL_FLOAT(0.f, sample.shotWeight);
  TEST_ASSERT_EQUAL_FLOAT(mlPerClick, sample.waterPumped);

  Profile profile;
  PhaseProfiler profiler(profile);
  eepromValues_t cfg{};
  estimate.forceStart();
  estimate.update(sample, profiler.getCurrentPhase(), cfg, true);
  sample.smoothedPumpFlow = 1.3236f;
  for (int i = 0; i < 60; ++i) {
    const int clicks = 1 + i % 2;
    sample.pumpFlow = clicks * mlPerClick / 0.06f;
    estimate.accumulate(sample, clicks * mlPerClick);
  }
  TEST_ASSERT_FLOAT_WITHIN(0.0001f, 90.f * 0.052944f, sample.shotWeight);
  TEST_ASSERT_FLOAT_WITHIN(0.0001f, 91.f * 0.052944f, sample.waterPumped);

  const auto before = sample;
  sample.pumpFlow = 0.f;
  estimate.accumulate(sample, 0.f);
  TEST_ASSERT_EQUAL_FLOAT(before.shotWeight, sample.shotWeight);
  TEST_ASSERT_EQUAL_FLOAT(before.waterPumped, sample.waterPumped);
  TEST_ASSERT_EQUAL_FLOAT(0.f, sample.weightFlow);
}

void test_flow_window_uses_pressure_at_each_pulse() {
  pumpInit(50, 0.2225f);
  PredictiveWeight estimate;
  // 50 ms window with three pulses at 20 ms spacing. The final pressure
  // alone would give 0.398920 mL and miss the earlier, larger pulses.
  estimate.addPulses(1, 2.f);
  estimate.addPulses(0, 2.2f);
  estimate.addPulses(1, 2.4f);
  estimate.addPulses(0, 2.6f);
  estimate.addPulses(1, 2.8f);
  const auto sample = estimate.takePulses();
  TEST_ASSERT_EQUAL(3, sample.clicks);
  TEST_ASSERT_FLOAT_WITHIN(0.000001f, 0.42996914f, sample.volumeMl);

  estimate.addPulses(1, 2.8f);
  estimate.addPulses(1, 2.4f);
  estimate.addPulses(1, 2.f);
  TEST_ASSERT_FLOAT_WITHIN(0.000001f, sample.volumeMl, estimate.takePulses().volumeMl);
  const auto empty = estimate.takePulses();
  TEST_ASSERT_EQUAL(0, empty.clicks);
  TEST_ASSERT_EQUAL_FLOAT(0.f, empty.volumeMl);
}

void test_partial_pulse_window_preserves_volume_across_tare() {
  pumpInit(60, 0.2225f);
  PredictiveWeight estimate;
  SensorState state{};
  estimate.addPulses(2, 6.f);
  estimate.accumulate(state, estimate.takePulses().volumeMl);
  TEST_ASSERT_EQUAL_FLOAT(0.f, state.shotWeight);
  TEST_ASSERT_FLOAT_WITHIN(0.000001f, 0.13828f, state.waterPumped);
  estimate.reset();

  estimate.forceStart();
  estimate.addPulses(1, 9.f);
  estimate.accumulate(state, estimate.takePulses().volumeMl);
  TEST_ASSERT_FLOAT_WITHIN(0.000001f, 0.04412f, state.shotWeight);
  TEST_ASSERT_FLOAT_WITHIN(0.000001f, 0.18240f, state.waterPumped);
  estimate.addPulses(1, 9.f);
  estimate.reset();
  TEST_ASSERT_EQUAL(0, estimate.takePulses().clicks);
}

void test_sparse_pulses_allow_steady_pressure_output_without_counting_empty_windows() {
  auto cfg = getEepromDefaults();
  cfg.activeProfile = 4;
  Profile profile;
  profile.addPhase({PHASE_TYPE::PHASE_TYPE_PRESSURE, Transition(6.f), 2.f, {}});
  PhaseProfiler profiler(profile);
  PredictiveWeight estimate;
  SensorState sample{};
  sample.pressure = sample.smoothedPressure = 6.f;
  auto sampleFlow = [&](float flow, long clicks) {
    sample.pumpClicks = clicks * 20.f;
    sample.smoothedPumpFlow = flow;
    sample.pumpFlowChangeSpeed = estimate.flowChangeSpeed(flow, clicks, 50);
    estimate.update(sample, profiler.getCurrentPhase(), cfg);
  };
  sampleFlow(0.6f, 1);
  TEST_ASSERT_FALSE(estimate.isOutputFlow());
  sampleFlow(0.53f, 0);
  sampleFlow(0.46f, 0);
  TEST_ASSERT_FALSE(estimate.isOutputFlow());
  sampleFlow(0.63f, 1);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.2f, sample.pumpFlowChangeSpeed);
  TEST_ASSERT_TRUE(estimate.isOutputFlow());

  estimate.reset();
  sampleFlow(0.6f, 1);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 12.f, sample.pumpFlowChangeSpeed);
  sampleFlow(1.0f, 1);
  TEST_ASSERT_FALSE(estimate.isOutputFlow());
}

void test_tare_preserves_controller_window() {
  pumpInit(50, 0.2225f);
  PredictiveWeight estimate;
  SensorState state{};
  estimate.forceStart();
  estimate.addPulses(1, 4.f);
  estimate.captureBeforeTare(1, 4.f);
  estimate.tare(state);
  estimate.forceStart();
  estimate.addPulses(1, 6.f);
  const auto rates = estimate.takePulses();
  estimate.settleVolume(state);
  estimate.settleVolume(state);
  TEST_ASSERT_EQUAL(3, rates.clicks);
  TEST_ASSERT_EQUAL_FLOAT(getPumpFlowPerClick(4.f) + 2 * getPumpFlowPerClick(6.f), rates.volumeMl);
  TEST_ASSERT_EQUAL_FLOAT(2 * getPumpFlowPerClick(4.f) + getPumpFlowPerClick(6.f), state.waterPumped);
  TEST_ASSERT_EQUAL_FLOAT(getPumpFlowPerClick(6.f), state.shotWeight);
}

void runAllPredictiveWeightTests() {
  RUN_TEST(test_tare_preserves_controller_window);
  RUN_TEST(test_predictive_weight_waits_for_valid_steady_flow);
  RUN_TEST(test_predictive_weight_tracks_flow_preinfusion_into_pressure_soak);
  RUN_TEST(test_preinfusion_peak_between_flow_samples_counts_only_after_pressure_drops);
  RUN_TEST(test_manual_flow_is_independent_of_selected_profile);
  RUN_TEST(test_predictive_weight_counts_each_pulse_once);
  RUN_TEST(test_flow_window_uses_pressure_at_each_pulse);
  RUN_TEST(test_partial_pulse_window_preserves_volume_across_tare);
  RUN_TEST(test_sparse_pulses_allow_steady_pressure_output_without_counting_empty_windows);
}
