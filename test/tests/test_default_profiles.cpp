#include <cstring>

#include <unity.h>
#include <ArduinoFake.h>

#include "../../src/eeprom_data/default_profiles.h"
#include "../../src/eeprom_data/eeprom_metadata.h"
#include "../../src/settings_save.h"
// ArduinoFake's generic EEPROM lacks STM32's buffered get/put operations.
#define EEPROM mockFlashStorage
#include "../../src/eeprom_data/eeprom_data.cpp"
#undef EEPROM

void test_default_profiles_are_blackpill_ordered(void) {
  TEST_ASSERT_EQUAL_STRING("Rao Best Practice", defaultsProfile[0].name);
  TEST_ASSERT_EQUAL_STRING("Classic 9 Bar", defaultsProfile[1].name);
  TEST_ASSERT_EQUAL_STRING("Light Roast Flow", defaultsProfile[2].name);
  TEST_ASSERT_EQUAL_STRING("Blooming Espresso", defaultsProfile[3].name);
  TEST_ASSERT_EQUAL_STRING("Dark Roast Comfort", defaultsProfile[4].name);
}

void test_default_profiles_stop_manually(void) {
  TEST_ASSERT_TRUE(eepromValuesValid(getEepromDefaults()));
  for (const auto &profile : defaultsProfile) {
    TEST_ASSERT_FALSE(profile.stopOnWeightState);
    TEST_ASSERT_EQUAL_FLOAT(0.f, profile.preinfusionFilled);
  }
  TEST_ASSERT_EQUAL_UINT16(8, defaultsProfile[0].soakTimeFlow);
  TEST_ASSERT_EQUAL_FLOAT(0.f, defaultsProfile[0].soakBelowPressure);
  TEST_ASSERT_EQUAL_FLOAT(0.f, defaultsProfile[3].soakAboveWeight);
  TEST_ASSERT_EQUAL_FLOAT(0.6f, defaultsProfile[3].soakBelowPressure);
  TEST_ASSERT_EQUAL_UINT16(30, defaultsProfile[3].soakTimeFlow);
}

void test_eeprom_v13_migration_preserves_custom_profiles_and_calibration() {
  eepromMetadata_t record{};
  record.version = 13;
  record.timestamp = 1234;
  record.checksum = record.version ^ record.timestamp;
  auto &values = record.values;
  values = getEepromDefaults();
  values.pumpFlowAtZero = 0.235f;
  values.activeProfile = 3;
  for (auto &p : values.profiles) p.stopOnWeightState = true;
  values.profiles[3].soakAboveWeight = 5.f;
  values.profiles[0].preinfusionFilled = 600.f;
  values.profiles[0].soakBelowPressure = 4.f;
  values.profiles[0].name[23] = 'x'; // v13 did not zero trailing bytes
  values.profiles[3].preinfusionFilled = 650.f;
  values.profiles[3].mfProfileSlope = 70;
  values.profiles[4].preinfusionFilled = 600.f;
  TEST_ASSERT_TRUE(eepromRecordValid(record));
  migrateStockProfilesV13(values);
  TEST_ASSERT_EQUAL_FLOAT(0.f, values.profiles[0].preinfusionFilled);
  TEST_ASSERT_EQUAL_FLOAT(0.f, values.profiles[0].soakBelowPressure);
  TEST_ASSERT_EQUAL_FLOAT(650.f, values.profiles[3].preinfusionFilled);
  TEST_ASSERT_EQUAL_UINT16(70, values.profiles[3].mfProfileSlope);
  TEST_ASSERT_EQUAL_FLOAT(0.f, values.profiles[4].preinfusionFilled);
  TEST_ASSERT_EQUAL_FLOAT(0.235f, values.pumpFlowAtZero);
  TEST_ASSERT_EQUAL_UINT8(3, values.activeProfile);
  record.checksum ^= 1u;
  TEST_ASSERT_FALSE(eepromRecordValid(record));
}

void test_v14_manual_soaks_apply_without_boot_write_and_preserve_custom_settings() {
  using namespace fakeit;
  ArduinoFakeReset();
  When(Method(ArduinoFake(), millis)).AlwaysReturn(1234ul);
  mockFlashStorage = {};
  eepromMetadata_t saved{};
  saved.version = EEPROM_DATA_VERSION;
  auto &cfg = saved.values;
  cfg = getEepromDefaults();
  cfg.activeProfile = 1;
  cfg.profiles[0].preinfusionFilled = 600.f;
  cfg.profiles[0].soakBelowPressure = 4.f;
  cfg.profiles[2].shotDose = 23.f;
  cfg.profiles[3].preinfusionFilled = 650.f;
  cfg.profiles[3].soakAboveWeight = 5.f;
  cfg.profiles[4].setpoint = 92;
  cfg.profiles[4].preinfusionFilled = 600.f;
  saved.checksum = eepromCrc(saved);
  std::memcpy(mockFlashStorage.flash.data(), &saved, sizeof(saved));
  eepromInit();
  auto live = eepromGetCurrentValues();
  TEST_ASSERT_EQUAL_UINT(0, mockFlashStorage.writes);
  TEST_ASSERT_EQUAL_UINT8(1, live.activeProfile);
  for (int i = 0; i < MAX_PROFILES; ++i) {
    const auto &expected = (i == 0 || i == 3) ? defaultsProfile[i] : cfg.profiles[i];
    TEST_ASSERT_TRUE(sameProfile(expected, live.profiles[i]));
  }
  live.profiles[0].soakBelowPressure = 4.f;
  live.profiles[3].soakAboveWeight = 5.f;
  TEST_ASSERT_TRUE(eepromWrite(live));
  eepromInit();
  TEST_ASSERT_EQUAL_UINT(1, mockFlashStorage.writes);
  TEST_ASSERT_TRUE(sameProfile(live.profiles[0], eepromGetCurrentValues().profiles[0]));
  TEST_ASSERT_TRUE(sameProfile(live.profiles[3], eepromGetCurrentValues().profiles[3]));
  ArduinoFakeReset();
}

void test_soak_edits_leave_nonmatching_profiles_alone() {
  auto cfg = getEepromDefaults();
  cfg.profiles[0].preinfusionFilled = 600.f;
  cfg.profiles[0].soakBelowPressure = 1.5f;
  cfg.profiles[3].preinfusionFilled = 650.f;
  cfg.profiles[3].soakAboveWeight = 5.f;
  std::strcpy(cfg.profiles[3].name, "Custom");
  const auto original = cfg;
  updateManualSoaks(cfg);
  TEST_ASSERT_TRUE(sameProfile(original.profiles[0], cfg.profiles[0]));
  TEST_ASSERT_TRUE(sameProfile(original.profiles[3], cfg.profiles[3]));
}

void test_eeprom_crc_and_range_checks_reject_bad_settings() {
  eepromMetadata_t record{};
  record.version = EEPROM_DATA_VERSION;
  auto &values = record.values;
  values = getEepromDefaults();
  record.checksum = eepromCrc(record);
  TEST_ASSERT_TRUE(eepromRecordValid(record));
  values.profiles[2].setpoint++;
  TEST_ASSERT_FALSE(eepromRecordValid(record));
  values.activeProfile = MAX_PROFILES;
  record.checksum = eepromCrc(record);
  TEST_ASSERT_FALSE(eepromRecordValid(record));
  values = getEepromDefaults();
  values.profiles[0].setpoint = UINT16_MAX;
  TEST_ASSERT_FALSE(eepromValuesValid(values));
  values = getEepromDefaults();
  values.steamSetPoint = 163; // +7 offset reaches the raw cutoff
  TEST_ASSERT_FALSE(eepromValuesValid(values));
  values = getEepromDefaults();
  values.profiles[0].preinfusionBar = 10.1f;
  TEST_ASSERT_FALSE(eepromValuesValid(values));
  values = getEepromDefaults();
  values.profiles[0].tpProfilingFlowRestriction = NAN;
  TEST_ASSERT_FALSE(eepromValuesValid(values));
  values = getEepromDefaults();
  values.pumpFlowAtZero = NAN;
  TEST_ASSERT_FALSE(eepromValuesValid(values));
  values = getEepromDefaults();
  std::memset(values.profiles[0].name, 'X', PROFILE_NAME_LENGTH);
  TEST_ASSERT_FALSE(eepromValuesValid(values));
  values = getEepromDefaults();
  std::memset(&values.profiles[0].preinfusionState, 2, 1);
  TEST_ASSERT_FALSE(eepromValuesValid(values));
}

void test_eeprom_skips_unchanged_settings_despite_unused_bytes() {
  const auto values = getEepromDefaults();
  eepromMetadata_t saved{};
  saved.version = EEPROM_DATA_VERSION;
  saved.timestamp = 1234;
  saved.values = values;
  saved.values.profiles[2].name[PROFILE_NAME_LENGTH - 1] = 'x';
  constexpr auto padding = offsetof(eepromValues_t, activeProfile) + sizeof(values.activeProfile);
  static_assert(padding < offsetof(eepromValues_t, profiles), "Expected v14 alignment padding");
  reinterpret_cast<uint8_t *>(&saved.values)[padding] = 0x5a;
  saved.checksum = eepromCrc(saved);
  TEST_ASSERT_TRUE(eepromAlreadySaved(saved, values));

  auto edited = values;
  edited.activeProfile = 1;
  TEST_ASSERT_FALSE(eepromAlreadySaved(saved, edited));
  edited = values;
  edited.pumpFlowAtZero = 0.235f;
  TEST_ASSERT_FALSE(eepromAlreadySaved(saved, edited));
  edited = values;
  edited.profiles[MAX_PROFILES - 1].setpoint++;
  TEST_ASSERT_FALSE(eepromAlreadySaved(saved, edited));
  edited = values;
  edited.profiles[1].name[0] = 'X';
  TEST_ASSERT_FALSE(eepromAlreadySaved(saved, edited));
}

void test_eeprom_rewrites_matching_legacy_or_corrupt_record() {
  const auto values = getEepromDefaults();
  eepromMetadata_t saved{};
  saved.version = 13;
  saved.timestamp = 1234;
  saved.values = values;
  saved.checksum = saved.timestamp ^ saved.version;
  TEST_ASSERT_TRUE(eepromRecordValid(saved));
  TEST_ASSERT_FALSE(eepromAlreadySaved(saved, values));
  saved.version = EEPROM_DATA_VERSION;
  saved.checksum = eepromCrc(saved);
  TEST_ASSERT_TRUE(eepromAlreadySaved(saved, values));
  saved.checksum ^= 1u;
  TEST_ASSERT_FALSE(eepromAlreadySaved(saved, values));
  saved.values.activeProfile = MAX_PROFILES;
  saved.checksum = eepromCrc(saved);
  TEST_ASSERT_FALSE(eepromAlreadySaved(saved, saved.values));
}

void test_eeprom_startup_reads_once_then_verifies_only_required_writes() {
  using namespace fakeit;
  ArduinoFakeReset();
  When(Method(ArduinoFake(), millis)).AlwaysReturn(1234ul);
  for (int version : {0, 13, EEPROM_DATA_VERSION}) {
    mockFlashStorage = {};
    eepromMetadata_t record{};
    record.version = version;
    record.values = getEepromDefaults();
    record.values.pumpFlowAtZero = 0.2501f;
    record.checksum = version == 13 ? record.version ^ record.timestamp : eepromCrc(record);
    std::memcpy(mockFlashStorage.flash.data(), &record, sizeof(record));
    eepromInit();
    const unsigned writes = version == EEPROM_DATA_VERSION ? 0 : 1;
    TEST_ASSERT_EQUAL_UINT(writes, mockFlashStorage.writes);
    TEST_ASSERT_EQUAL_UINT(1 + writes, mockFlashStorage.fills);
    const auto live = eepromGetCurrentValues();
    TEST_ASSERT_EQUAL_FLOAT(version == 0 ? getEepromDefaults().pumpFlowAtZero : 0.2501f, live.pumpFlowAtZero);
    TEST_ASSERT_TRUE(eepromSaveIfChanged(live));
    TEST_ASSERT_EQUAL_UINT(writes, mockFlashStorage.writes);
    TEST_ASSERT_EQUAL_UINT(2 + writes, mockFlashStorage.fills);
  }
  ArduinoFakeReset();
}

void test_eeprom_failed_save_preserves_current_values_and_can_retry() {
  using namespace fakeit;
  ArduinoFakeReset();
  When(Method(ArduinoFake(), millis)).AlwaysReturn(1234ul);
  mockFlashStorage = {};
  eepromInit();
  auto next = eepromGetCurrentValues();
  next.pumpFlowAtZero = 0.2501f;
  mockFlashStorage.failWrite = true;
  TEST_ASSERT_FALSE(eepromSaveIfChanged(next));
  TEST_ASSERT_EQUAL_FLOAT(getEepromDefaults().pumpFlowAtZero, eepromGetCurrentValues().pumpFlowAtZero);
  mockFlashStorage.failWrite = false;
  TEST_ASSERT_TRUE(eepromSaveIfChanged(next));
  TEST_ASSERT_EQUAL_UINT(3, mockFlashStorage.writes);
  TEST_ASSERT_EQUAL_FLOAT(0.2501f, eepromGetCurrentValues().pumpFlowAtZero);
  ArduinoFakeReset();
}

void test_eeprom_rechecks_flash_before_skipping_a_save() {
  using namespace fakeit;
  ArduinoFakeReset();
  When(Method(ArduinoFake(), millis)).AlwaysReturn(1234ul);
  mockFlashStorage = {};
  eepromInit();
  auto values = eepromGetCurrentValues();
  mockFlashStorage.flash[offsetof(eepromMetadata_t, checksum)] ^= 1u;
  TEST_ASSERT_TRUE(eepromSaveIfChanged(values));
  TEST_ASSERT_EQUAL_UINT(2, mockFlashStorage.writes);
  TEST_ASSERT_TRUE(eepromSaveIfChanged(values));
  values.activeProfile = MAX_PROFILES;
  TEST_ASSERT_FALSE(eepromSaveIfChanged(values));
  TEST_ASSERT_EQUAL_UINT(2, mockFlashStorage.writes);
  TEST_ASSERT_EQUAL_UINT8(0, eepromGetCurrentValues().activeProfile);
  ArduinoFakeReset();
}

void test_page_save_keeps_live_edits_on_other_pages_out_of_flash() {
  const auto original = getEepromDefaults();
  auto stored = original;
  auto edited = original;
  edited.activeProfile = 2;
  edited.powerLineFrequency = 60;
  edited.profiles[0].setpoint = 90;
  edited.profiles[2].setpoint = 95;
  edited.steamSetPoint = 150;
  edited.profiles[2].shotDose = 17.f;
  edited.lcdSleep = 42;
  edited.basketPrefill = true;
  edited.ledR = 77;

  TEST_ASSERT_TRUE(stageSettingsPage(NextionPage::SettingsBoiler, edited, stored));
  TEST_ASSERT_EQUAL_UINT16(95, stored.profiles[2].setpoint);
  TEST_ASSERT_EQUAL_UINT16(150, stored.steamSetPoint);
  TEST_ASSERT_EQUAL_UINT16(original.profiles[0].setpoint, stored.profiles[0].setpoint);
  TEST_ASSERT_EQUAL_FLOAT(original.profiles[2].shotDose, stored.profiles[2].shotDose);
  TEST_ASSERT_EQUAL_UINT16(original.lcdSleep, stored.lcdSleep);
  TEST_ASSERT_FALSE(stored.basketPrefill);
  TEST_ASSERT_EQUAL_UINT8(original.ledR, stored.ledR);
  TEST_ASSERT_TRUE(stageSettingsPage(NextionPage::ShotSettings, edited, stored));
  TEST_ASSERT_EQUAL_FLOAT(17.f, stored.profiles[2].shotDose);
  TEST_ASSERT_TRUE(stageSettingsPage(NextionPage::SettingsSystem, edited, stored));
  TEST_ASSERT_EQUAL_UINT16(42, stored.lcdSleep);
  TEST_ASSERT_TRUE(stageSettingsPage(NextionPage::BrewMore, edited, stored));
  TEST_ASSERT_TRUE(stored.basketPrefill);
  TEST_ASSERT_TRUE(stageSettingsPage(NextionPage::Led, edited, stored));
  TEST_ASSERT_EQUAL_UINT8(77, stored.ledR);
  TEST_ASSERT_EQUAL_UINT8(original.activeProfile, stored.activeProfile);
  TEST_ASSERT_EQUAL_UINT16(original.powerLineFrequency, stored.powerLineFrequency);
  TEST_ASSERT_FALSE(stageSettingsPage(NextionPage::Home, edited, stored));
  edited.activeProfile = MAX_PROFILES;
  TEST_ASSERT_FALSE(stageSettingsPage(NextionPage::SettingsBoiler, edited, stored));
}

void test_page_save_uses_visible_mode_and_keeps_hidden_profile_values() {
  for (bool flow : {false, true}) {
    auto stored = getEepromDefaults();
    auto &saved = stored.profiles[1];
    saved.preinfusionFlowState = !flow;
    auto edited = stored;
    edited.activeProfile = 1;
    auto &profile = edited.profiles[1];
    profile.preinfusionFlowState = profile.tpType = profile.mfProfileState = flow;
    profile.soakTimeFlow = 10;
    profile.soakTimePressure = 11;
    profile.preinfusionFlowTime = 12;
    profile.preinfusionSec = 13;
    profile.tfProfileSlope = 14;
    profile.tpProfilingSlope = 15;
    profile.mfProfileSlope = 16;
    profile.mpProfilingSlope = 17;

    TEST_ASSERT_TRUE(stageSettingsPage(NextionPage::BrewSoak, edited, stored));
    TEST_ASSERT_EQUAL(!flow, saved.preinfusionFlowState);
    TEST_ASSERT_EQUAL_UINT16(flow ? 10 : 0, saved.soakTimeFlow);
    TEST_ASSERT_EQUAL_UINT16(flow ? 0 : 11, saved.soakTimePressure);
    TEST_ASSERT_TRUE(stageSettingsPage(NextionPage::BrewPreinfusion, edited, stored));
    TEST_ASSERT_EQUAL(flow, saved.preinfusionFlowState);
    TEST_ASSERT_EQUAL_UINT16(flow ? 12 : 0, saved.preinfusionFlowTime);
    TEST_ASSERT_EQUAL_UINT16(flow ? 0 : 13, saved.preinfusionSec);
    TEST_ASSERT_TRUE(stageSettingsPage(NextionPage::BrewTransitionProfile, edited, stored));
    TEST_ASSERT_EQUAL(flow, saved.tpType);
    TEST_ASSERT_EQUAL_UINT16(flow ? 14 : 0, saved.tfProfileSlope);
    TEST_ASSERT_EQUAL_UINT16(flow ? 0 : 15, saved.tpProfilingSlope);
    TEST_ASSERT_TRUE(stageSettingsPage(NextionPage::BrewProfiling, edited, stored));
    TEST_ASSERT_EQUAL(flow, saved.mfProfileState);
    TEST_ASSERT_EQUAL_UINT16(flow ? 16 : 0, saved.mfProfileSlope);
    TEST_ASSERT_EQUAL_UINT16(flow ? 0 : 17, saved.mpProfilingSlope);
  }
}

void test_soak_save_tracks_live_mode_without_persisting_unsaved_switch() {
  using namespace fakeit;
  ArduinoFakeReset();
  When(Method(ArduinoFake(), millis)).AlwaysReturn(1234ul);
  mockFlashStorage = {};
  auto saved = getEepromDefaults();
  auto &bloom = saved.profiles[3];
  bloom.preinfusionFlowState = true;
  bloom.soakTimeFlow = 30;
  bloom.soakTimePressure = 0;
  bloom.stopOnWeightState = false;
  TEST_ASSERT_TRUE(eepromWrite(saved));

  auto edited = saved;
  edited.activeProfile = 3;
  edited.profiles[3].preinfusionFlowState = false;
  edited.profiles[3].soakTimePressure = 12;
  edited.steamSetPoint = 150;
  mockFlashStorage.failWrite = true;
  TEST_ASSERT_FALSE(saveSettingsPage(NextionPage::BrewSoak, edited));
  TEST_ASSERT_EQUAL_UINT16(0, eepromGetCurrentValues().profiles[3].soakTimePressure);
  mockFlashStorage.failWrite = false;
  TEST_ASSERT_TRUE(saveSettingsPage(NextionPage::BrewSoak, edited));
  const auto actual = eepromGetCurrentValues();
  bloom.soakTimePressure = 12;
  TEST_ASSERT_TRUE(sameProfile(bloom, actual.profiles[3]));
  TEST_ASSERT_EQUAL_UINT8(saved.activeProfile, actual.activeProfile);
  TEST_ASSERT_EQUAL_UINT16(saved.steamSetPoint, actual.steamSetPoint);
  ArduinoFakeReset();
}

void test_power_loss_and_unchanged_page_save() {
  using namespace fakeit;
  ArduinoFakeReset();
  When(Method(ArduinoFake(), millis)).AlwaysReturn(1234ul);
  mockFlashStorage = {};
  auto original = getEepromDefaults();
  original.activeProfile = 1;
  original.profiles[2].shotDose = 23.f;
  original.profiles[4].setpoint = 92;
  original.pumpFlowAtZero = 0.2501f;
  TEST_ASSERT_TRUE(eepromWrite(original));
  TEST_ASSERT_TRUE(saveSettingsPage(NextionPage::SettingsSystem, original));
  TEST_ASSERT_EQUAL_UINT(1, mockFlashStorage.writes);
  TEST_ASSERT_EQUAL_UINT(0, mockFlashStorage.backups);

  auto edited = original;
  edited.lcdSleep++;
  mockFlashStorage.failBackup = true;
  TEST_ASSERT_FALSE(saveSettingsPage(NextionPage::SettingsSystem, edited));
  TEST_ASSERT_EQUAL_UINT(1, mockFlashStorage.writes);
  mockFlashStorage.failBackup = false;
  mockFlashStorage.interruptWrite = true;
  TEST_ASSERT_FALSE(saveSettingsPage(NextionPage::SettingsSystem, edited));
  mockFlashStorage.interruptWrite = false;
  mockFlashStorage.initialized = false;
  eepromInit();
  auto restored = eepromGetCurrentValues();
  TEST_ASSERT_EQUAL_UINT(2, mockFlashStorage.writes);
  TEST_ASSERT_EQUAL_UINT(original.lcdSleep, restored.lcdSleep);
  TEST_ASSERT_EQUAL_UINT(1, restored.activeProfile);
  TEST_ASSERT_EQUAL_FLOAT(original.pumpFlowAtZero, restored.pumpFlowAtZero);
  for (int i = 0; i < MAX_PROFILES; ++i)
    TEST_ASSERT_TRUE(sameProfile(original.profiles[i], restored.profiles[i]));
  TEST_ASSERT_TRUE(saveSettingsPage(NextionPage::SettingsSystem, edited));
  mockFlashStorage.initialized = false;
  eepromInit();
  TEST_ASSERT_EQUAL_UINT(edited.lcdSleep, eepromGetCurrentValues().lcdSleep);
  ArduinoFakeReset();
}

void runAllDefaultProfileTests(void) {
  RUN_TEST(test_power_loss_and_unchanged_page_save);
  RUN_TEST(test_default_profiles_are_blackpill_ordered);
  RUN_TEST(test_default_profiles_stop_manually);
  RUN_TEST(test_v14_manual_soaks_apply_without_boot_write_and_preserve_custom_settings);
  RUN_TEST(test_soak_edits_leave_nonmatching_profiles_alone);
  RUN_TEST(test_eeprom_v13_migration_preserves_custom_profiles_and_calibration);
  RUN_TEST(test_eeprom_crc_and_range_checks_reject_bad_settings);
  RUN_TEST(test_eeprom_skips_unchanged_settings_despite_unused_bytes);
  RUN_TEST(test_eeprom_rewrites_matching_legacy_or_corrupt_record);
  RUN_TEST(test_eeprom_startup_reads_once_then_verifies_only_required_writes);
  RUN_TEST(test_eeprom_failed_save_preserves_current_values_and_can_retry);
  RUN_TEST(test_eeprom_rechecks_flash_before_skipping_a_save);
  RUN_TEST(test_page_save_keeps_live_edits_on_other_pages_out_of_flash);
  RUN_TEST(test_page_save_uses_visible_mode_and_keeps_hidden_profile_values);
  RUN_TEST(test_soak_save_tracks_live_mode_without_persisting_unsaved_switch);
}
