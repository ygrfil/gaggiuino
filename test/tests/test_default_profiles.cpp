#include <cstring>

#include <unity.h>

#include "../../src/eeprom_data/default_profiles.h"
#include "../../src/eeprom_data/eeprom_metadata.h"

void test_default_profiles_are_blackpill_ordered(void) {
  TEST_ASSERT_EQUAL_STRING("Rao Best Practice", defaultsProfile[0].name);
  TEST_ASSERT_EQUAL_STRING("Classic 9 Bar", defaultsProfile[1].name);
  TEST_ASSERT_EQUAL_STRING("Light Roast Flow", defaultsProfile[2].name);
  TEST_ASSERT_EQUAL_STRING("Blooming Espresso", defaultsProfile[3].name);
  TEST_ASSERT_EQUAL_STRING("Dark Roast Comfort", defaultsProfile[4].name);
}

void test_default_profiles_use_estimated_shot_stop_targets(void) {
  TEST_ASSERT_TRUE(eepromValuesValid(getEepromDefaults()));
  for (const auto &profile : defaultsProfile) {
    TEST_ASSERT_TRUE(profile.stopOnWeightState);
    TEST_ASSERT_EQUAL_FLOAT(0.f, profile.preinfusionFilled);
  }
  TEST_ASSERT_EQUAL_UINT16(8, defaultsProfile[0].soakTimeFlow);
  TEST_ASSERT_EQUAL_FLOAT(0.f, defaultsProfile[0].soakBelowPressure);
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

void runAllDefaultProfileTests(void) {
  RUN_TEST(test_default_profiles_are_blackpill_ordered);
  RUN_TEST(test_default_profiles_use_estimated_shot_stop_targets);
  RUN_TEST(test_eeprom_v13_migration_preserves_custom_profiles_and_calibration);
  RUN_TEST(test_eeprom_crc_and_range_checks_reject_bad_settings);
}
