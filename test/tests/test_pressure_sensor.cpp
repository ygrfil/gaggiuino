#include <unity.h>
#include <ArduinoFake.h>
#include "../../src/peripherals/pressure_sensor.cpp"

void test_ads_fault_requires_reinitialization(void) {
  using namespace fakeit;
  ArduinoFakeReset();
  When(Method(ArduinoFake(Wire), end)).AlwaysReturn();
  When(Method(ArduinoFake(), digitalRead)).AlwaysReturn(HIGH);
  float bar = 4.f;
  ads.connected = false;
  TEST_ASSERT_FALSE(adsInit());
  TEST_ASSERT_FALSE(getPressure(bar));
  TEST_ASSERT_EQUAL_FLOAT(4.f, bar);

  ads.connected = true;
  ads.counts = 0;
  TEST_ASSERT_FALSE(adsInit());
  ads.counts = 166;
  TEST_ASSERT_TRUE(adsInit());
  TEST_ASSERT_TRUE(getPressure(bar));
  TEST_ASSERT_EQUAL_FLOAT(0.f, bar);
  ads.counts = 1166;
  TEST_ASSERT_TRUE(getPressure(bar));
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 9.f, bar);

  ads.connected = false;
  TEST_ASSERT_FALSE(getPressure(bar));
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 9.f, bar);
  ads.connected = true;
  TEST_ASSERT_FALSE(getPressure(bar));
  TEST_ASSERT_TRUE(adsInit());
  TEST_ASSERT_TRUE(getPressure(bar));
}

void test_ads_rejects_stuck_bus_and_out_of_range_values(void) {
  using namespace fakeit;
  ArduinoFakeReset();
  When(Method(ArduinoFake(Wire), end)).AlwaysReturn();
  When(Method(ArduinoFake(), digitalRead)).AlwaysReturn(HIGH);
  ads.connected = true;
  ads.counts = 110; // below -0.5 bar
  TEST_ASSERT_FALSE(adsInit());
  ads.counts = 2047;
  TEST_ASSERT_FALSE(adsInit());
  ads.counts = 111;
  TEST_ASSERT_TRUE(adsInit());
  When(Method(ArduinoFake(), digitalRead)).AlwaysReturn(LOW);
  float bar = 2.f;
  TEST_ASSERT_FALSE(getPressure(bar));
  TEST_ASSERT_EQUAL_FLOAT(2.f, bar);
  ArduinoFakeReset();
}

void runAllPressureSensorTests(void) {
  RUN_TEST(test_ads_fault_requires_reinitialization);
  RUN_TEST(test_ads_rejects_stuck_bus_and_out_of_range_values);
}
