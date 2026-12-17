#include <ArduinoFake.h>
#include "mock.h"
#include "../src/peripherals/pump.cpp"
#include "../../src/eeprom_data/default_profiles.h"
#include "utils/test-utils.h"

void test_pump_clicks_for_flow(void) {
  pumpInit(50, 0.2225f);
  TEST_ASSERT_EQUAL_FLOAT_ACCURACY(32, getClicksPerSecondForFlow(5, 2), 0);
  TEST_ASSERT_EQUAL_FLOAT_ACCURACY(50, getClicksPerSecondForFlow(10, 9), 0);
  TEST_ASSERT_EQUAL_FLOAT_ACCURACY(0, getClicksPerSecondForFlow(0, 0), 0);
}

void test_pump_get_flow(void) {
  pumpInit(50, 0.2225f);
  TEST_ASSERT_FLOAT_WITHIN(0.00001f, 0.052944f, getPumpFlowPerClick(9.f));
  TEST_ASSERT_EQUAL_FLOAT_ACCURACY(5.f, getPumpFlow(getClicksPerSecondForFlow(5, 2), 2), 1);
  TEST_ASSERT_EQUAL_FLOAT_ACCURACY(4.5f, getPumpFlow(getClicksPerSecondForFlow(4.5, 5), 5), 1);
}

void test_invalid_pump_model_never_requests_full_duty(void) {
  pumpInit(50, 0.2225f);
  TEST_ASSERT_TRUE(isPumpPressureValid(-0.5f));
  TEST_ASSERT_TRUE(isPumpPressureValid(10.6f));
  TEST_ASSERT_FALSE(isPumpPressureValid(10.7f));
  TEST_ASSERT_EQUAL_FLOAT(getPumpFlowPerClick(0.f), getPumpFlowPerClick(PRESSURE_CALIBRATION.bar(109)));
  TEST_ASSERT_FALSE(isPumpPressureValid(NAN));
  TEST_ASSERT_EQUAL_FLOAT(0.f, getPumpFlow(50.f, 11.f));
  TEST_ASSERT_EQUAL_FLOAT(0.f, getClicksPerSecondForFlow(2.f, 11.f));
  TEST_ASSERT_EQUAL_FLOAT(0.f, getClicksPerSecondForFlow(NAN, 9.f));
  TEST_ASSERT_EQUAL_FLOAT(0.f, getClicksPerSecondForFlow(-1.f, 9.f));
  SensorState sample{};
  sample.smoothedPressure = 11.f;
  sample.smoothedPumpFlow = 1.f;
  setPumpFullOn();
  setPumpPressure(9.f, -1.f, sample);
  TEST_ASSERT_EQUAL(0, pump.lastValue);
  setPumpFullOn();
  setPumpFlow(2.f, 0.f, sample);
  TEST_ASSERT_EQUAL(0, pump.lastValue);
  sample.smoothedPressure = 6.f;
  setPumpFullOn();
  setPumpFlow(0.f, 9.f, sample);
  TEST_ASSERT_EQUAL(0, pump.lastValue);
  sample.pressure = NAN;
  setPumpFullOn();
  setPumpPressure(9.f, -1.f, sample);
  TEST_ASSERT_EQUAL(0, pump.lastValue);
  setPumpFullOn();
  setPumpFlow(2.f, 9.f, sample);
  TEST_ASSERT_EQUAL(0, pump.lastValue);
  pumpInit(0, 0.2225f);
  TEST_ASSERT_FALSE(isPumpPressureValid(0.f));
  pumpInit(50, 0.2225f);
}

void test_light_roast_preinfusion_respects_raw_pressure_before_filter_catches_up() {
  using namespace fakeit;
  ArduinoFakeReset();
  When(Method(ArduinoFake(), millis)).AlwaysReturn(1000ul);
  const auto cfg = getEepromDefaults();
  const auto& light = cfg.profiles[2];
  pumpInit(cfg.powerLineFrequency, cfg.pumpFlowAtZero);
  SensorState sample{};
  sample.smoothedPumpFlow = light.preinfusionFlowVol;
  sample.smoothedPressure = 1.f; // Still below half the 2.5 bar restriction.
  sample.pressure = 1.f;
  setPumpFlow(light.preinfusionFlowVol, light.preinfusionFlowPressureTarget, sample);
  TEST_ASSERT_GREATER_THAN(0, pump.lastValue);
  TEST_ASSERT_EQUAL_UINT8(pump.lastValue, pumpCommand());

  sample.pressure = light.preinfusionFlowPressureTarget;
  setPumpFlow(light.preinfusionFlowVol, light.preinfusionFlowPressureTarget, sample);
  TEST_ASSERT_EQUAL(0, pump.lastValue);
  TEST_ASSERT_EQUAL_UINT8(0, pumpCommand());
  ArduinoFakeReset();
}

void test_light_roast_extraction_cuts_power_on_either_reading_and_recovers_gradually() {
  using namespace fakeit;
  ArduinoFakeReset();
  unsigned long now = 8000;
  When(Method(ArduinoFake(), millis)).AlwaysDo([&now]() { return now; });
  const auto cfg = getEepromDefaults();
  const auto& light = cfg.profiles[2];
  pumpInit(cfg.powerLineFrequency, cfg.pumpFlowAtZero);
  SensorState sample{};
  const float flow = (light.mfProfileStart + light.mfProfileEnd) * 0.5f;
  sample.smoothedPumpFlow = flow;
  auto brew = [&](float raw, float filtered) {
    sample.pressure = raw;
    sample.smoothedPressure = filtered;
    now += 10;
    setPumpFlow(flow, light.mfProfilingPressureRestriction, sample);
    return pump.lastValue;
  };
  TEST_ASSERT_GREATER_THAN(0, brew(8.f, 8.f));
  TEST_ASSERT_EQUAL(0, brew(9.2f, 8.2f));
  TEST_ASSERT_EQUAL(0, brew(8.9f, 9.1f));
  // The flow estimate still corresponds to almost full duty at 8.9 bar.
  const auto resumed = brew(8.9f, 8.9f);
  TEST_ASSERT_GREATER_THAN(0, resumed);
  TEST_ASSERT_LESS_THAN(5, resumed);
  ArduinoFakeReset();
}

void test_all_stock_profiles_stop_pump_at_main_pressure_limit() {
  using namespace fakeit;
  ArduinoFakeReset();
  When(Method(ArduinoFake(), millis)).AlwaysReturn(1000ul);
  const auto cfg = getEepromDefaults();
  for (const auto& p : cfg.profiles) {
    pumpInit(cfg.powerLineFrequency, cfg.pumpFlowAtZero);
    SensorState sample{};
    sample.smoothedPumpFlow = 3.f;
    sample.pressure = p.mfProfileState ? p.mfProfilingPressureRestriction : p.mpProfilingStart;
    sample.smoothedPressure = sample.pressure - 1.f;
    setPumpFullOn();
    if (p.mfProfileState) setPumpFlow(p.mfProfileStart, p.mfProfilingPressureRestriction, sample);
    else setPumpPressure(p.mpProfilingStart, p.mpProfilingFlowRestriction, sample);
    TEST_ASSERT_EQUAL_MESSAGE(0, pump.lastValue, p.name);
  }
  ArduinoFakeReset();
}

void test_manual_and_unrestricted_flow_back_off_before_model_limit() {
  using namespace fakeit;
  ArduinoFakeReset();
  When(Method(ArduinoFake(), millis)).AlwaysReturn(1000ul);
  for (float restriction : {0.f, -1.f}) {
    pumpInit(50, 0.2225f);
    SensorState sample{};
    sample.pressure = sample.smoothedPressure = 2.f;
    setPumpFlow(2.5f, restriction, sample);
    TEST_ASSERT_GREATER_THAN(0, pump.lastValue);
    sample.smoothedPumpFlow = 2.5f;
    sample.pressure = sample.smoothedPressure = 10.f;
    TEST_ASSERT_TRUE(isPumpPressureValid(sample.pressure));
    setPumpFlow(2.5f, restriction, sample);
    TEST_ASSERT_EQUAL(0, pump.lastValue);
  }
  ArduinoFakeReset();
}

void runAllPumpTests() {
  RUN_TEST(test_pump_clicks_for_flow);
  RUN_TEST(test_pump_get_flow);
  RUN_TEST(test_invalid_pump_model_never_requests_full_duty);
  RUN_TEST(test_light_roast_preinfusion_respects_raw_pressure_before_filter_catches_up);
  RUN_TEST(test_light_roast_extraction_cuts_power_on_either_reading_and_recovers_gradually);
  RUN_TEST(test_all_stock_profiles_stop_pump_at_main_pressure_limit);
  RUN_TEST(test_manual_and_unrestricted_flow_back_off_before_model_limit);
}
