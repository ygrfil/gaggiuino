#include <unity.h>
#include "pressure_controller.h"

void test_pressure_controller_respects_startup_floor_and_max_output(void) {
  PressureController controller;

  const float first = controller.update(
    PressureControllerInput{
      .targetPressure = 9.0f,
      .currentPressure = 0.2f,
      .pressureChangeSpeed = 0.0f,
      .basePumpPct = 0.0f,
      .maxPumpPct = 0.30f
    },
    0
  );

  TEST_ASSERT_TRUE(first >= 0.22f);
  TEST_ASSERT_TRUE(first <= 0.30f);
}

void test_pressure_controller_recovers_when_pressure_overshoots(void) {
  PressureController controller;
  PressureControllerInput input{
    .targetPressure = 9.f,
    .currentPressure = 8.f,
    .pressureChangeSpeed = 0.3f,
    .basePumpPct = 0.8f
  };
  TEST_ASSERT_TRUE(controller.update(input, 0) > 0.f);
  TEST_ASSERT_TRUE(controller.update(input, 500) > 0.8f);

  // A new reading can arrive in the same millisecond as the last pump command.
  input.currentPressure = 9.f;
  TEST_ASSERT_EQUAL_FLOAT(0.f, controller.update(input, 500));
  input.currentPressure = 9.8f;
  TEST_ASSERT_EQUAL_FLOAT(0.f, controller.update(input, 510));

  // No residual integral from before the cut should drive the next command.
  input.currentPressure = 8.f;
  input.pressureChangeSpeed = -1.f;
  input.basePumpPct = 0.f;
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.105f, controller.update(input, 610));
}

void test_pressure_controller_turns_off_for_zero_target(void) {
  PressureController controller;
  controller.update(
    PressureControllerInput{
      .targetPressure = 9.0f,
      .currentPressure = 1.0f,
      .pressureChangeSpeed = 0.0f,
      .basePumpPct = 0.0f,
      .maxPumpPct = 1.0f
    },
    0
  );

  TEST_ASSERT_EQUAL_FLOAT(0.0f, controller.update(
    PressureControllerInput{
      .targetPressure = 0.0f,
      .currentPressure = 1.0f,
      .pressureChangeSpeed = 0.0f,
      .basePumpPct = 0.0f,
      .maxPumpPct = 1.0f
    },
    1000
  ));
}

void test_pressure_controller_applies_tighter_flow_cap_in_same_tick() {
  PressureController controller;
  PressureControllerInput input{.targetPressure = 9.f, .currentPressure = 8.f, .basePumpPct = 0.8f};
  TEST_ASSERT_EQUAL_FLOAT(0.8f, controller.update(input, 500));
  input.maxPumpPct = 0.1f;
  TEST_ASSERT_EQUAL_FLOAT(0.1f, controller.update(input, 500));
  input.maxPumpPct = 1.f;
  TEST_ASSERT_TRUE(controller.update(input, 510) < 0.12f);
}

void runAllPressureControllerTests(void) {
  RUN_TEST(test_pressure_controller_applies_tighter_flow_cap_in_same_tick);
  RUN_TEST(test_pressure_controller_respects_startup_floor_and_max_output);
  RUN_TEST(test_pressure_controller_recovers_when_pressure_overshoots);
  RUN_TEST(test_pressure_controller_turns_off_for_zero_target);
}
