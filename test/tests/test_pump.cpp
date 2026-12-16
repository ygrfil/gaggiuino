#include "mock.h"
#include "../src/peripherals/pump.cpp"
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
  TEST_ASSERT_FALSE(isPumpPressureValid(-1.49f));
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
  pumpInit(0, 0.2225f);
  TEST_ASSERT_FALSE(isPumpPressureValid(0.f));
  pumpInit(50, 0.2225f);
}

void runAllPumpTests() {
  RUN_TEST(test_pump_clicks_for_flow);
  RUN_TEST(test_pump_get_flow);
  RUN_TEST(test_invalid_pump_model_never_requests_full_duty);
}
