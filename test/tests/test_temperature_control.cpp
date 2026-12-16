#include <unity.h>
#include <ArduinoFake.h>
#include "mock.h"
#include "../../src/peripherals/temperature_control.cpp"
#include "../../src/functional/just_do_coffee.cpp"

namespace {
uint32_t heaterTestTime;
uint8_t boilerLevel;
int displayedMode;

void resetHeaterTest() {
  using namespace fakeit;
  ArduinoFakeReset();
  heaterTestTime = 100;
  When(Method(ArduinoFake(), millis)).AlwaysDo([]() -> unsigned long { return heaterTestTime; });
  When(Method(ArduinoFake(), digitalWrite)).AlwaysDo([](uint8_t pin, uint8_t level) {
    if (pin == relayPin) boilerLevel = level;
  });
  temperatureControlInit();
  setPumpOff();
  displayedMode = -1;
}
}

void lcdTargetState(int mode) {
  displayedMode = mode;
}

void test_brew_pid_uses_sensor_time_and_switches_between_samples(void) {
  resetHeaterTest();
  eepromValues_t cfg{};
  ACTIVE_PROFILE(cfg).setpoint = 94;
  SensorState state{};
  state.temperature = 92.f;
  state.temperatureSampleMs = heaterTestTime;
  temperatureControlApplyBrew(cfg, state, true);
  TEST_ASSERT_EQUAL(HIGH, boilerLevel);
  heaterTestTime += 99;
  temperatureControlApplyBrew(cfg, state, true);

  // The rise took 100 ms, even though the previous loop was 1 ms ago.
  heaterTestTime++;
  state.temperature = 92.25f;
  state.temperatureSampleMs = heaterTestTime;
  temperatureControlApplyBrew(cfg, state, true);
  TEST_ASSERT_EQUAL(HIGH, boilerLevel);
  heaterTestTime += 60;
  temperatureControlApplyBrew(cfg, state, true);
  TEST_ASSERT_EQUAL(LOW, boilerLevel);
}

void test_steam_requires_switch_and_refills_only_during_heating(void) {
  resetHeaterTest();
  eepromValues_t cfg{};
  cfg.steamSetPoint = 155;
  cfg.offsetTemp = 7;
  SensorState state{};
  state.steamSwitchState = true;
  state.temperature = 102.f;
  state.smoothedPressure = state.pressure = 4.f;
  steamCtrl(cfg, state);
  TEST_ASSERT_EQUAL(HIGH, boilerLevel);
  TEST_ASSERT_EQUAL(0, pump.lastValue);
  state.temperature = 103.f;
  steamCtrl(cfg, state);
  TEST_ASSERT_EQUAL(3, pump.lastValue);
  TEST_ASSERT_EQUAL((int)HEATING::MODE_steam, displayedMode);
  state.steamSwitchState = false;
  steamCtrl(cfg, state);
  TEST_ASSERT_EQUAL(LOW, boilerLevel);
  TEST_ASSERT_EQUAL(0, pump.lastValue);
  TEST_ASSERT_EQUAL((int)HEATING::MODE_brew, displayedMode);
  state.steamSwitchState = true;
  state.temperature = 155.f;
  steamCtrl(cfg, state);
  TEST_ASSERT_EQUAL(LOW, boilerLevel);
  TEST_ASSERT_EQUAL(0, pump.lastValue);
}

void test_steam_faults_inhibit_heater_and_pump(void) {
  resetHeaterTest();
  TEST_ASSERT_FALSE(isRawTemperatureValid(0.f));
  TEST_ASSERT_TRUE(isRawTemperatureValid(169.75f));
  TEST_ASSERT_FALSE(isRawTemperatureValid(170.f));
  TEST_ASSERT_FALSE(isRawTemperatureValid(NAN));
  eepromValues_t cfg{};
  cfg.steamSetPoint = 155;
  cfg.offsetTemp = 7;
  SensorState state{};
  state.steamSwitchState = true;
  state.temperature = 130.f;
  state.pressure = PRESSURE_CUTOFF_BAR;
  steamCtrl(cfg, state);
  TEST_ASSERT_EQUAL(LOW, boilerLevel);
  TEST_ASSERT_EQUAL(0, pump.lastValue);
  state.pressure = 0.f;
  state.temperature = NAN;
  steamCtrl(cfg, state);
  TEST_ASSERT_EQUAL(LOW, boilerLevel);
  TEST_ASSERT_EQUAL(0, pump.lastValue);
  state.temperature = 130.f;
  cfg.steamSetPoint = 165; // Combined target would exceed the raw limit.
  steamCtrl(cfg, state);
  TEST_ASSERT_EQUAL(LOW, boilerLevel);
  TEST_ASSERT_EQUAL(0, pump.lastValue);
  cfg.steamSetPoint = 155;
  temperatureControlSetStandby(true);
  steamCtrl(cfg, state);
  TEST_ASSERT_EQUAL(LOW, boilerLevel);
  TEST_ASSERT_EQUAL(0, pump.lastValue);
  temperatureControlSetStandby(false);
}

void test_hot_water_respects_release_and_cutoff(void) {
  resetHeaterTest();
  SensorState state{};
  state.hotWaterSwitchState = true;
  state.temperature = 90.f;
  hotWaterMode(state);
  TEST_ASSERT_EQUAL(HIGH, boilerLevel);
  TEST_ASSERT_EQUAL(80, pump.lastValue);
  state.hotWaterSwitchState = false;
  hotWaterMode(state);
  TEST_ASSERT_EQUAL(LOW, boilerLevel);
  TEST_ASSERT_EQUAL(0, pump.lastValue);
  state.hotWaterSwitchState = true;
  state.smoothedPressure = PRESSURE_CUTOFF_BAR;
  hotWaterMode(state);
  TEST_ASSERT_EQUAL(LOW, boilerLevel);
  TEST_ASSERT_EQUAL(0, pump.lastValue);
  ArduinoFakeReset();
}

void runAllTemperatureControlTests(void) {
  RUN_TEST(test_brew_pid_uses_sensor_time_and_switches_between_samples);
  RUN_TEST(test_steam_requires_switch_and_refills_only_during_heating);
  RUN_TEST(test_steam_faults_inhibit_heater_and_pump);
  RUN_TEST(test_hot_water_respects_release_and_cutoff);
}
