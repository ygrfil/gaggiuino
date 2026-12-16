#include <unity.h>
#include "../../src/functional/machine_control.h"
#include "../../src/functional/descale.h"

void test_switch_clocks_are_independent_across_rollover() {
  SwitchTimer steam, water;
  const uint32_t start = UINT32_MAX - 1000;
  TEST_ASSERT_FALSE(steam.expired(true, start, STEAM_TIMEOUT));
  TEST_ASSERT_FALSE(water.expired(true, start + 100, MAX_HOT_WATER_MS));
  TEST_ASSERT_FALSE(steam.expired(true, start + MAX_HOT_WATER_MS, STEAM_TIMEOUT));
  TEST_ASSERT_TRUE(water.expired(true, start + 100 + MAX_HOT_WATER_MS, MAX_HOT_WATER_MS));
  TEST_ASSERT_TRUE(water.active());
  TEST_ASSERT_FALSE(water.expired(false, start + STEAM_TIMEOUT, MAX_HOT_WATER_MS));
  TEST_ASSERT_FALSE(water.active());
  TEST_ASSERT_TRUE(steam.expired(true, start + STEAM_TIMEOUT, STEAM_TIMEOUT));
  TEST_ASSERT_TRUE(steam.expired(true, start + STEAM_TIMEOUT + 1, STEAM_TIMEOUT));
  TEST_ASSERT_FALSE(steam.expired(false, start + STEAM_TIMEOUT + 2, STEAM_TIMEOUT));
  TEST_ASSERT_FALSE(steam.expired(true, start + STEAM_TIMEOUT + 3, STEAM_TIMEOUT));
}

void test_fill_waits_for_permission_and_a_response() {
  using State = BoilerFill::State;
  BoilerFill fill;
  TEST_ASSERT_TRUE(fill.update(2999, true, 20, 0, 0, true) == State::WAITING);
  TEST_ASSERT_TRUE(fill.update(9100, false, 20, 0, 0, true) == State::WAITING);
  TEST_ASSERT_TRUE(fill.update(9200, true, 20, 0, 0, true) == State::FILLING);
  TEST_ASSERT_TRUE(fill.update(9900, true, 20, 0.4f, 0.4f, true) == State::FILLING);
  TEST_ASSERT_TRUE(fill.update(10200, true, 20, 0.4f, 0.4f, false) == State::FILLING);
  TEST_ASSERT_TRUE(fill.update(10210, true, 20, 0.4f, 0.4f, true) == State::READY);
  BoilerFill warm;
  TEST_ASSERT_TRUE(warm.update(500, true, 86, 0, 0, true) == State::READY);
}

void test_fill_cannot_resume_after_failure_or_mistake_filter_settling_for_a_rise() {
  using State = BoilerFill::State;
  BoilerFill fill;
  fill.update(3000, true, 20, 0.1f, 0.05f, true);
  fill.update(3050, true, 20, 0.1f, 0.1f, true);
  TEST_ASSERT_TRUE(fill.update(7999, true, 20, 0.1f, 0.1f, true) == State::FILLING);
  TEST_ASSERT_TRUE(fill.update(8000, true, 20, 0.1f, 0.1f, true) == State::FAILED);
  TEST_ASSERT_TRUE(fill.update(9000, true, 95, 1, 1, true) == State::FAILED);
  BoilerFill interrupted;
  interrupted.update(3000, true, 20, 0, 0, true);
  TEST_ASSERT_TRUE(interrupted.update(3010, false, 20, 0, 0, true) == State::FAILED);
  BoilerFill fault;
  fault.update(3000, true, 20, 0, 0, true);
  fault.cancel();
  TEST_ASSERT_TRUE(fault.update(4200, true, 20, 0, 0, true) == State::FAILED);
}

void test_idle_pressure_release_is_bounded_and_cancelable() {
  using State = IdlePressureRelease::State;
  IdlePressureRelease release;
  TEST_ASSERT_TRUE(release.update(30000, false, 95, 2) == State::IDLE);
  TEST_ASSERT_TRUE(release.update(60000, true, 100, 2) == State::IDLE);
  TEST_ASSERT_TRUE(release.update(89999, true, 95, 2) == State::IDLE);
  TEST_ASSERT_TRUE(release.update(90000, true, 95, 2) == State::RELEASING);
  TEST_ASSERT_TRUE(release.update(91000, false, 95, 2) == State::IDLE);
  TEST_ASSERT_TRUE(release.update(121000, true, 95, 2) == State::RELEASING);
  TEST_ASSERT_TRUE(release.update(124000, true, 95, 2) == State::FAILED);
  TEST_ASSERT_TRUE(release.update(125000, false, 95, 2) == State::FAILED);
  TEST_ASSERT_TRUE(release.update(125010, true, 95, 0.5f) == State::IDLE);
}

void test_backflush_has_bounded_prime_and_latched_cycles() {
  Backflush flush;
  TEST_ASSERT_EQUAL(100, flush.update(6999, 6).power);
  TEST_ASSERT_EQUAL(0, flush.update(7000, 6).power);
  TEST_ASSERT_EQUAL(0, flush.update(11999, 0).power);
  TEST_ASSERT_EQUAL(100, flush.update(12000, 0).power);
  TEST_ASSERT_NULL(flush.update(61999, 0).stopReason);
  TEST_ASSERT_EQUAL_STRING("FINISHED", flush.update(62000, 0).stopReason);
  Backflush low;
  TEST_ASSERT_EQUAL(100, low.update(9999, 0).power);
  TEST_ASSERT_EQUAL(0, low.update(10000, 0).power);
  TEST_ASSERT_NOT_NULL(low.update(10000, 0).stopReason);
}

void test_descale_time_drives_pulses_and_finish() {
  TEST_ASSERT_EQUAL(10, descaleStep(29999).power);
  TEST_ASSERT_EQUAL(0, descaleStep(30000).power);
  TEST_ASSERT_EQUAL(30, descaleStep(90000).power);
  TEST_ASSERT_EQUAL(100, descaleStep(100999).power);
  TEST_ASSERT_EQUAL(0, descaleStep(101000).power);
  TEST_ASSERT_EQUAL(100, descaleStep(101200).power);
  TEST_ASSERT_EQUAL(0, descaleStep(102200).power);
  TEST_ASSERT_EQUAL(100, descaleStep(102400).power);
  TEST_ASSERT_EQUAL(3, descaleStep(103400).progress);
  const auto end = descaleStep(33 * 103400 + 30000);
  TEST_ASSERT_EQUAL(100, end.progress);
  TEST_ASSERT_EQUAL(0, end.power);
  TEST_ASSERT_EQUAL_STRING("FINISHED", end.stopReason);
}

void runAllMachineControlTests() {
  RUN_TEST(test_switch_clocks_are_independent_across_rollover);
  RUN_TEST(test_fill_waits_for_permission_and_a_response);
  RUN_TEST(test_fill_cannot_resume_after_failure_or_mistake_filter_settling_for_a_rise);
  RUN_TEST(test_idle_pressure_release_is_bounded_and_cancelable);
  RUN_TEST(test_backflush_has_bounded_prime_and_latched_cycles);
  RUN_TEST(test_descale_time_drives_pulses_and_finish);
}
