#include <unity.h>
#include "../../src/eeprom_data/default_profiles.h"
#include "../../src/functional/machine_control.h"
#include "../../src/functional/descale.h"
#include "../../src/peripherals/pressure_calibration.h"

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

void test_intermittent_pressure_recovery_does_not_restart_fill_on_one_valid_sample() {
  PressureRecovery recovery;
  TEST_ASSERT_FALSE(recovery.waiting(0, false, true));
  const uint32_t start = UINT32_MAX - 1000;
  recovery.begin();
  TEST_ASSERT_TRUE(recovery.waiting(start, false, true));
  for (uint32_t t = 10; t < 3000; t += 10)
    TEST_ASSERT_TRUE(recovery.waiting(start + t, false, true));
  TEST_ASSERT_TRUE(recovery.waiting(start + 3000, true, true));
  for (uint32_t t = 3010; t < 6010; t += 10)
    TEST_ASSERT_TRUE(recovery.waiting(start + t, false, true));
  TEST_ASSERT_TRUE(recovery.waiting(start + 6010, false, false));
  // A stale interval invalidates an otherwise complete recovery.
  for (uint32_t t = 6250; t < 9250; t += 10)
    TEST_ASSERT_TRUE(recovery.waiting(start + t, false, true));
  TEST_ASSERT_FALSE(recovery.waiting(start + 9250, false, true));
  recovery.begin();
  TEST_ASSERT_TRUE(recovery.waiting(11000, false, true));
}

void test_fill_gen2_timing() {
  using State = BoilerFill::State;
  BoilerFill fill;
  fill.observe(0.f, 0.f);
  TEST_ASSERT_TRUE(fill.update(2999, true, 20) == State::WAITING);
  TEST_ASSERT_TRUE(fill.update(3000, true, 20) == State::FILLING);
  TEST_ASSERT_TRUE(fill.update(4000, true, 20) == State::FILLING);
  TEST_ASSERT_TRUE(fill.update(4001, true, 20) == State::READY);
  BoilerFill late;
  late.observe(0.f, 0.f);
  TEST_ASSERT_TRUE(late.update(9000, false, 20) == State::WAITING);
  TEST_ASSERT_TRUE(late.update(9100, true, 85) == State::FILLING);
  TEST_ASSERT_TRUE(late.update(10100, true, 85) == State::FILLING);
  TEST_ASSERT_TRUE(late.update(10101, true, 85) == State::READY);
  BoilerFill warm;
  TEST_ASSERT_TRUE(warm.update(0, true, 86) == State::READY);
}

void test_fill_gen2_settling_and_timeout() {
  using State = BoilerFill::State;
  BoilerFill fill;
  fill.update(3000, true, 20);
  fill.observe(0.f, 0.02f);
  TEST_ASSERT_TRUE(fill.update(4001, true, 20) == State::FILLING);
  fill.observe(0.001f, 0.f);
  TEST_ASSERT_TRUE(fill.update(7999, true, 20) == State::FILLING);
  TEST_ASSERT_TRUE(fill.update(8000, true, 20) == State::READY);
  BoilerFill rising;
  rising.update(3000, true, 20);
  rising.observe(0.f, 0.019f);
  TEST_ASSERT_TRUE(rising.update(4100, true, 20) == State::READY);
}

void test_late_fill_pause_preserves_deadline() {
  using State = BoilerFill::State;
  BoilerFill fill;
  TEST_ASSERT_TRUE(fill.update(9000, true, 20) == State::FILLING);
  TEST_ASSERT_TRUE(fill.pauseForPressure(9200));
  TEST_ASSERT_TRUE(fill.update(9600, true, 20) == State::FILLING);
  TEST_ASSERT_TRUE(fill.update(13999, true, 20) == State::FILLING);
  TEST_ASSERT_TRUE(fill.update(14000, true, 20) == State::READY);
  BoilerFill hot;
  TEST_ASSERT_TRUE(hot.update(9000, true, 86) == State::READY);
}

void test_fill_recovery_keeps_deadline_and_cancellation() {
  using State = BoilerFill::State;
  BoilerFill fill;
  fill.update(3000, true, 20);
  TEST_ASSERT_TRUE(fill.pauseForPressure(3500));
  TEST_ASSERT_TRUE(fill.paused());
  TEST_ASSERT_TRUE(fill.update(4050, true, 20) == State::FILLING);
  TEST_ASSERT_FALSE(fill.pauseForPressure(4100));
  TEST_ASSERT_TRUE(fill.update(8000, true, 20) == State::READY);
  BoilerFill interrupted;
  interrupted.update(3000, true, 20);
  TEST_ASSERT_TRUE(interrupted.update(3010, false, 20) == State::FAILED);
  TEST_ASSERT_TRUE(interrupted.update(8100, true, 20) == State::FAILED);
}

void test_startup_pressure_must_clear_before_the_recovery_interval() {
  PressureRecovery recovery;
  TEST_ASSERT_FALSE(recovery.checkStartupPressure(11.2f, 0.f));
  TEST_ASSERT_FALSE(recovery.checkStartupPressure(10.9f, 10.9f));
  TEST_ASSERT_FALSE(recovery.checkStartupPressure(0.f, 10.f));
  TEST_ASSERT_TRUE(recovery.checkStartupPressure(0.f, 0.f));
  for (uint32_t t = 5000; t < 8000; t += 10)
    TEST_ASSERT_TRUE(recovery.waiting(t, false, true));
  TEST_ASSERT_FALSE(recovery.checkStartupPressure(10.f, 0.f));
  TEST_ASSERT_TRUE(recovery.checkStartupPressure(0.f, 0.f));
  for (uint32_t t = 8010; t < 11010; t += 10)
    TEST_ASSERT_TRUE(recovery.waiting(t, false, true));
  TEST_ASSERT_FALSE(recovery.waiting(11010, false, true));
}

void test_switch_release_requires_a_continuous_off_interval() {
  SwitchTimer allOff;
  TEST_ASSERT_FALSE(allOff.expired(true, 100, SWITCH_RELEASE_MS));
  TEST_ASSERT_FALSE(allOff.expired(false, 110, SWITCH_RELEASE_MS));
  TEST_ASSERT_FALSE(allOff.expired(true, 120, SWITCH_RELEASE_MS));
  TEST_ASSERT_FALSE(allOff.expired(true, 169, SWITCH_RELEASE_MS));
  TEST_ASSERT_TRUE(allOff.expired(true, 170, SWITCH_RELEASE_MS));
}

void test_residual_pressure_cannot_trigger_preinfusion_before_a_fresh_rise() {
  using State = PreinfusionStart::State;
  PreinfusionStart start;
  for (int id : {0, 3}) {
    const auto& p = defaultsProfile[id];
    const float cap = p.preinfusionFlowPressureTarget;
    start.reset(p);
    TEST_ASSERT_TRUE(start.update(0, cap) == State::WAITING);
    TEST_ASSERT_TRUE(start.update(10, cap - 0.1f) == State::READY);
    TEST_ASSERT_TRUE(start.update(500, cap) == State::READY);
    start.reset(p);
    TEST_ASSERT_TRUE(start.update(p.preinfusionFlowTime * 1000, cap) == State::FAILED);
  }
  start.reset(defaultsProfile[2]); // Light Roast exits preinfusion on time.
  TEST_ASSERT_TRUE(start.update(0, 3.f) == State::READY);
}

void test_pressure_release_excludes_lockout_and_preserves_a_failed_release() {
  using State = IdlePressureRelease::State;
  IdlePressureRelease release;
  release.suspend(50000);
  TEST_ASSERT_TRUE(release.update(50001, true, 95, 2) == State::IDLE);
  TEST_ASSERT_TRUE(release.update(80000, true, 95, 2) == State::RELEASING);
  release.suspend(81000);
  TEST_ASSERT_TRUE(release.update(84000, true, 95, 2) == State::IDLE);
  TEST_ASSERT_TRUE(release.update(111000, true, 95, 2) == State::RELEASING);
  TEST_ASSERT_TRUE(release.update(114000, true, 95, 2) == State::FAILED);
  release.suspend(115000);
  TEST_ASSERT_TRUE(release.update(115001, true, 95, 2) == State::FAILED);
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
  RUN_TEST(test_switch_release_requires_a_continuous_off_interval);
  RUN_TEST(test_fill_gen2_timing);
  RUN_TEST(test_late_fill_pause_preserves_deadline);
  RUN_TEST(test_fill_gen2_settling_and_timeout);
  RUN_TEST(test_fill_recovery_keeps_deadline_and_cancellation);
  RUN_TEST(test_intermittent_pressure_recovery_does_not_restart_fill_on_one_valid_sample);
  RUN_TEST(test_residual_pressure_cannot_trigger_preinfusion_before_a_fresh_rise);
  RUN_TEST(test_pressure_release_excludes_lockout_and_preserves_a_failed_release);
  RUN_TEST(test_startup_pressure_must_clear_before_the_recovery_interval);
  RUN_TEST(test_idle_pressure_release_is_bounded_and_cancelable);
  RUN_TEST(test_backflush_has_bounded_prime_and_latched_cycles);
  RUN_TEST(test_descale_time_drives_pulses_and_finish);
}
