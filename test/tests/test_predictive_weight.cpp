#include <unity.h>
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
  estimate.setIsForceStarted(true);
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

void runAllPredictiveWeightTests() {
  RUN_TEST(test_predictive_weight_waits_for_valid_steady_flow);
  RUN_TEST(test_predictive_weight_tracks_flow_preinfusion_into_pressure_soak);
  RUN_TEST(test_manual_flow_is_independent_of_selected_profile);
  RUN_TEST(test_predictive_weight_counts_each_pulse_once);
}
