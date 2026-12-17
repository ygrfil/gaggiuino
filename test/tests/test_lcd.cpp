#include <unity.h>

#include "../../src/lcd/lcd_protocol.h"

void test_lcd_sentinel_and_narrowing() {
  TEST_ASSERT_FALSE(lcd::numberValid(UINT32_MAX, UINT32_MAX));
  TEST_ASSERT_FALSE(lcd::numberValid(0x10001u));
  TEST_ASSERT_FALSE(lcd::numberValid(256u + 1, MAX_PROFILES));
  TEST_ASSERT_FALSE(lcd::numberValid(2, 1));
  TEST_ASSERT_TRUE(lcd::numberValid(0, 1));
}

void test_lcd_native_page_numbers_do_not_alias_home() {
  TEST_ASSERT_TRUE(lcd::protocolPage(0) == NextionPage::Unknown);
  TEST_ASSERT_TRUE(lcd::protocolPage(1) == NextionPage::Home);
  TEST_ASSERT_TRUE(lcd::protocolPage(6) == NextionPage::BrewManual);
  TEST_ASSERT_TRUE(lcd::protocolPage(7) == NextionPage::Flush);
  TEST_ASSERT_TRUE(lcd::protocolPage(8) == NextionPage::Descale);
  TEST_ASSERT_TRUE(lcd::protocolPage(11) == NextionPage::Unknown);
  TEST_ASSERT_TRUE(lcd::protocolPage(17) == NextionPage::Unknown);
  TEST_ASSERT_TRUE(lcd::protocolPage(255) == NextionPage::Unknown);
}

void test_lcd_receives_complete_frames_only() {
  lcd::Frame frame;
  const uint8_t bytes[] = {0x71, 0x23, 0x01, 0, 0, 0xff, 0xff};
  for (auto byte : bytes) TEST_ASSERT_FALSE(frame.push(byte, 0));
  TEST_ASSERT_TRUE(frame.push(0xff, 1));
  TEST_ASSERT_EQUAL_UINT32(0x123, frame.number());
  for (auto byte : bytes) TEST_ASSERT_FALSE(frame.push(byte, 5));
  TEST_ASSERT_FALSE(frame.push(0xee, 5));
  TEST_ASSERT_FALSE(frame.push('#', 6));
  TEST_ASSERT_FALSE(frame.push(2, 6));
  TEST_ASSERT_FALSE(frame.push('T', 6));
  TEST_ASSERT_FALSE(frame.push(1, 100)); // timed out, do not fire a partial trigger
  TEST_ASSERT_FALSE(frame.push('#', 101));
  TEST_ASSERT_FALSE(frame.push(2, 101));
  TEST_ASSERT_FALSE(frame.push('P', 101));
  TEST_ASSERT_TRUE(frame.push(7, 101));
  TEST_ASSERT_EQUAL_UINT8(7, frame.bytes[3]);
}

void test_lcd_name_frame_boundaries() {
  lcd::Frame frame;
  TEST_ASSERT_FALSE(frame.push(0x70, 0));
  for (int i = 0; i < PROFILE_NAME_LENGTH - 1; ++i) TEST_ASSERT_FALSE(frame.push('a', 0));
  TEST_ASSERT_FALSE(frame.push(0xff, 0));
  TEST_ASSERT_FALSE(frame.push(0xff, 0));
  TEST_ASSERT_TRUE(frame.push(0xff, 0));
  TEST_ASSERT_EQUAL_UINT8(0, frame.bytes[PROFILE_NAME_LENGTH]);
  TEST_ASSERT_FALSE(frame.push(0x70, 1));
  for (int i = 0; i < PROFILE_NAME_LENGTH; ++i) TEST_ASSERT_FALSE(frame.push('b', 1));
  for (int i = 0; i < 3; ++i) TEST_ASSERT_FALSE(frame.push(0xff, 1));
}

void test_lcd_manual_flow_requires_fresh_valid_reply() {
  lcd::ManualFlow manual;
  int tenths = 0;
  TEST_ASSERT_TRUE(manual.requestDue(UINT32_MAX - 10));
  TEST_ASSERT_FALSE(manual.sample(tenths, 0));
  manual.accept(35, 1);
  TEST_ASSERT_TRUE(manual.sample(tenths, 1));
  TEST_ASSERT_EQUAL_INT(35, tenths);
  TEST_ASSERT_FALSE(manual.requestDue(20));
  TEST_ASSERT_TRUE(manual.requestDue(50));
  TEST_ASSERT_FALSE(manual.sample(tenths, 101));
  manual.accept(30, 151);
  TEST_ASSERT_FALSE(manual.sample(tenths, 151));
  TEST_ASSERT_TRUE(manual.requestDue(152));
  manual.accept(UINT32_MAX, 153);
  TEST_ASSERT_FALSE(manual.sample(tenths, 153));
}

void test_lcd_weight_format_has_room_for_units() {
  char text[16];
  TEST_ASSERT_TRUE(lcd::formatWeight(text, 100.f));
  TEST_ASSERT_EQUAL_STRING("100.0g", text);
  TEST_ASSERT_TRUE(lcd::formatWeight(text, 99.99f));
  TEST_ASSERT_EQUAL_STRING("100.0g", text);
  TEST_ASSERT_FALSE(lcd::formatWeight(text, NAN));
  char tooShort[6];
  TEST_ASSERT_FALSE(lcd::formatWeight(tooShort, 100.f));
}

void test_lcd_calibration_roundtrip() {
  for (uint32_t i = 2100; i <= 3100; ++i)
    TEST_ASSERT_EQUAL_UINT32(i, lcd::pumpCalibrationUnits(i / 10000.f));
}

void test_lcd_fault_survives_fill_popup() {
  lcd::PopupQueue queue;
  TEST_ASSERT_EQUAL_STRING("Filling boiler!", queue.next(3000, "Filling boiler!"));
  TEST_ASSERT_NULL(queue.next(3010, "PRESS I2C READ", lcd::Notice::Pressure));
  TEST_ASSERT_NULL(queue.next(3040, "TC OPEN", lcd::Notice::Temperature));
  TEST_ASSERT_NULL(queue.next(3050, "Settings not saved", lcd::Notice::Settings));
  TEST_ASSERT_NULL(queue.next(4150));
  TEST_ASSERT_EQUAL_STRING("TC OPEN", queue.next(4151, "Filling boiler!"));
  TEST_ASSERT_EQUAL_STRING("PRESS I2C READ", queue.next(5302));
  TEST_ASSERT_EQUAL_STRING("Settings not saved", queue.next(6453));
  TEST_ASSERT_NULL(queue.next(7604));
}

void runAllLcdTests() {
  RUN_TEST(test_lcd_fault_survives_fill_popup);
  RUN_TEST(test_lcd_calibration_roundtrip);
  RUN_TEST(test_lcd_sentinel_and_narrowing);
  RUN_TEST(test_lcd_native_page_numbers_do_not_alias_home);
  RUN_TEST(test_lcd_receives_complete_frames_only);
  RUN_TEST(test_lcd_name_frame_boundaries);
  RUN_TEST(test_lcd_manual_flow_requires_fresh_valid_reply);
  RUN_TEST(test_lcd_weight_format_has_room_for_units);
}
