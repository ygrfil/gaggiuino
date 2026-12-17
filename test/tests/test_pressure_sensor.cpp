#include <unity.h>
#include <ArduinoFake.h>
#include <utility>
#include "../../src/peripherals/pressure_sensor.cpp"

namespace {
uint8_t selectedRegister, transferError, bytesReturned, configBytes;
int byteIndex;

void resetPressureTest() {
  using namespace fakeit;
  ArduinoFakeReset();
  ads = ADS1015(0x48);
  retryable = false;
  fault = "PRESS ADC INIT";
  transferError = 0;
  bytesReturned = configBytes = 2;
  When(OverloadedMethod(ArduinoFake(Wire), begin, void())).AlwaysReturn();
  When(Method(ArduinoFake(Wire), setClock).Using(100000)).AlwaysReturn();
  When(Method(ArduinoFake(Wire), end)).AlwaysReturn();
  When(Method(ArduinoFake(), delay)).AlwaysReturn();
  When(Method(ArduinoFake(), digitalRead)).AlwaysReturn(HIGH);
  When(OverloadedMethod(ArduinoFake(Wire), beginTransmission, void(uint8_t))).AlwaysReturn();
  When(OverloadedMethod(ArduinoFake(Wire), write, size_t(uint8_t))).AlwaysDo([](uint8_t reg) -> size_t {
    selectedRegister = reg;
    return 1;
  });
  When(OverloadedMethod(ArduinoFake(Wire), endTransmission, uint8_t())).AlwaysDo([]() -> uint8_t {
    return ads.connected ? transferError : 2;
  });
  When(OverloadedMethod(ArduinoFake(Wire), requestFrom, uint8_t(uint8_t, uint8_t))).AlwaysDo(
    [](uint8_t address, uint8_t size) -> uint8_t {
      byteIndex = 0;
      if (address != 0x48 || size != 2) return 0;
      return selectedRegister == 1 ? configBytes : bytesReturned;
    });
  When(Method(ArduinoFake(Wire), read)).AlwaysDo([]() -> int {
    const uint16_t word = selectedRegister == 1 ? ads.config : ads.conversion;
    return byteIndex++ == 0 ? word >> 8 : word & 0xff;
  });
}
}

void test_ads_fault_requires_reinitialization(void) {
  resetPressureTest();
  float bar = 4.f;
  ads.connected = false;
  TEST_ASSERT_FALSE(adsInit(bar));
  TEST_ASSERT_FALSE(getPressure(bar));
  TEST_ASSERT_EQUAL_STRING("PRESS ADC INIT", pressureFault());
  TEST_ASSERT_TRUE(pressureFaultRetryable());
  TEST_ASSERT_EQUAL_FLOAT(4.f, bar);
  ads.connected = true;
  TEST_ASSERT_TRUE(adsInit(bar));
  TEST_ASSERT_NULL(pressureFault());
  TEST_ASSERT_FALSE(pressureFaultRetryable());
  TEST_ASSERT_EQUAL_FLOAT(0.f, bar);
  ads.conversion = 1166 << 4;
  TEST_ASSERT_TRUE(getPressure(bar));
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 9.f, bar);
  ads.connected = false;
  TEST_ASSERT_FALSE(getPressure(bar));
  TEST_ASSERT_EQUAL_STRING("PRESS I2C WRITE", pressureFault());
  TEST_ASSERT_TRUE(pressureFaultRetryable());
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 9.f, bar);
  ads.connected = true;
  TEST_ASSERT_FALSE(getPressure(bar));
  TEST_ASSERT_TRUE(adsInit(bar));
  TEST_ASSERT_TRUE(getPressure(bar));
  ArduinoFakeReset();
}

void test_ads_recovers_one_transient_transfer() {
  using namespace fakeit;
  resetPressureTest();
  float bar = 0.f;
  TEST_ASSERT_TRUE(adsInit(bar));
  ads.conversion = 109 << 4;
  When(OverloadedMethod(ArduinoFake(Wire), endTransmission, uint8_t())).Return(2, 0, 0, 2, 2);
  const char* recovered;
  TEST_ASSERT_TRUE(getPressure(bar, &recovered));
  TEST_ASSERT_EQUAL_STRING("PRESS I2C WRITE", recovered);
  TEST_ASSERT_NULL(pressureFault());
  TEST_ASSERT_EQUAL_FLOAT(-57.f / 111.11f, bar);
  TEST_ASSERT_FALSE(getPressure(bar, &recovered));
  TEST_ASSERT_NULL(recovered);
  TEST_ASSERT_EQUAL_STRING("PRESS I2C WRITE", pressureFault());
  When(OverloadedMethod(ArduinoFake(Wire), endTransmission, uint8_t())).AlwaysReturn(2);
  // One second of failed reads at the Gen 2 sample rate, then live recovery.
  for (unsigned ms = 0; ms < 1000; ms += PRESSURE_SAMPLE_MS) {
    TEST_ASSERT_FALSE(getPressure(bar, &recovered));
    TEST_ASSERT_TRUE(pressureTransportFailed());
    TEST_ASSERT_NULL(recovered);
    TEST_ASSERT_EQUAL_FLOAT(-57.f / 111.11f, bar);
  }
  When(OverloadedMethod(ArduinoFake(Wire), endTransmission, uint8_t())).AlwaysReturn(0);
  ads.conversion = 166 << 4;
  TEST_ASSERT_TRUE(getPressure(bar, &recovered));
  TEST_ASSERT_FALSE(pressureTransportFailed());
  TEST_ASSERT_NULL(pressureFault());
  TEST_ASSERT_EQUAL_FLOAT(0.f, bar);
  ArduinoFakeReset();
}

void test_ads_rejects_stuck_bus(void) {
  using namespace fakeit;
  resetPressureTest();
  float bar = 2.f;
  ads.conversion = 1554 << 4;
  TEST_ASSERT_TRUE(adsInit(bar));
  TEST_ASSERT_TRUE(getPressure(bar));
  TEST_ASSERT_TRUE(bar > PRESSURE_CUTOFF_BAR);
  When(Method(ArduinoFake(), digitalRead)).AlwaysReturn(LOW);
  TEST_ASSERT_FALSE(getPressure(bar));
  TEST_ASSERT_EQUAL_STRING("PRESS I2C BUS", pressureFault());
  TEST_ASSERT_TRUE(pressureFaultRetryable());
  TEST_ASSERT_FALSE(adsInit(bar));
  TEST_ASSERT_EQUAL_STRING("PRESS I2C BUS", pressureFault());
  TEST_ASSERT_TRUE(bar > PRESSURE_CUTOFF_BAR);
  ArduinoFakeReset();
}

void test_ads_discards_blackpill_prime_and_checks_each_sample() {
  using namespace fakeit;
  resetPressureTest();
  float bar = 4.f;
  ads.conversion = 0;
  When(Method(ArduinoFake(), delay)).AlwaysDo([](unsigned long ms) {
    if (ms >= 10) ads.conversion = 166 << 4;
  });
  TEST_ASSERT_TRUE(adsInit(bar));
  TEST_ASSERT_EQUAL(1, ads.primingReads);
  TEST_ASSERT_EQUAL(1, ads.continuousRequests);
  TEST_ASSERT_EQUAL(0, ads.singleRequests);
  TEST_ASSERT_EQUAL(0x408b, ads.config);
  TEST_ASSERT_EQUAL(1, ads.connectionChecks);
  Verify(Method(ArduinoFake(Wire), setClock).Using(100000)).Once();
  TEST_ASSERT_EQUAL_FLOAT(0.f, bar);
  ads.conversion = 1166 << 4;
  TEST_ASSERT_TRUE(getPressure(bar));
  TEST_ASSERT_EQUAL(1, ads.connectionChecks);
  TEST_ASSERT_EQUAL(1, ads.primingReads);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 9.f, bar);
  ArduinoFakeReset();
}

void test_ads_library_error_prevents_publishing_a_sample() {
  resetPressureTest();
  float bar = 0.f;
  TEST_ASSERT_TRUE(adsInit(bar));
  ads.conversion = 1166 << 4;
  ads.error = -1;
  TEST_ASSERT_FALSE(getPressure(bar));
  TEST_ASSERT_EQUAL_STRING("PRESS ADC CONFIG", pressureFault());
  TEST_ASSERT_TRUE(pressureFaultRetryable());
  TEST_ASSERT_EQUAL_FLOAT(0.f, bar);
  TEST_ASSERT_FALSE(getPressure(bar));
  TEST_ASSERT_TRUE(adsInit(bar));
  TEST_ASSERT_EQUAL(2, ads.primingReads);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 9.f, bar);
  ArduinoFakeReset();
}

void test_ads_rejects_wrong_config_short_reads_and_malformed_words() {
  resetPressureTest();
  float bar = 4.f;
  ads.acceptConfig = false;
  TEST_ASSERT_FALSE(adsInit(bar));
  TEST_ASSERT_EQUAL_STRING("PRESS ADC CONFIG", pressureFault());
  TEST_ASSERT_EQUAL_FLOAT(4.f, bar);
  ads.acceptConfig = true;
  TEST_ASSERT_TRUE(adsInit(bar));
  transferError = 3;
  ads.conversion = 1166 << 4;
  TEST_ASSERT_FALSE(getPressure(bar));
  TEST_ASSERT_EQUAL_STRING("PRESS I2C WRITE", pressureFault());
  TEST_ASSERT_EQUAL_FLOAT(0.f, bar);
  transferError = 0;
  ads.conversion = 166 << 4;
  TEST_ASSERT_TRUE(adsInit(bar));
  bytesReturned = 1;
  TEST_ASSERT_FALSE(getPressure(bar));
  TEST_ASSERT_EQUAL_STRING("PRESS I2C READ", pressureFault());
  TEST_ASSERT_TRUE(pressureFaultRetryable());
  bytesReturned = 2;
  TEST_ASSERT_TRUE(adsInit(bar));
  // A stale configuration register would look like ~7.8 bar after shifting.
  ads.conversion = 0x408b;
  TEST_ASSERT_FALSE(getPressure(bar));
  TEST_ASSERT_EQUAL_STRING("PRESS ADC DATA", pressureFault());
  TEST_ASSERT_TRUE(pressureFaultRetryable());
  TEST_ASSERT_EQUAL_FLOAT(0.f, bar);
  ArduinoFakeReset();
}

void test_ads_accepts_extreme_counts_at_startup() {
  resetPressureTest();
  float bar = 0.f;
  for (int count : {-2048, 0, 109, 1555, 2047}) {
    ads.conversion = static_cast<uint16_t>(count * 16);
    TEST_ASSERT_TRUE(adsInit(bar));
    TEST_ASSERT_NULL(pressureFault());
    TEST_ASSERT_EQUAL_FLOAT((count - 166) / 111.11f, bar);
  }
  ArduinoFakeReset();
}

void test_ads_rejects_configuration_changes_during_acquisition() {
  resetPressureTest();
  float bar = 0.f;
  // Reset, idle, wrong input, changed gain, single-shot, slower rate.
  for (uint16_t config : {0x8583, 0xc08b, 0x508b, 0x428b, 0x418b, 0x406b}) {
    ads.conversion = 1166 << 4;
    TEST_ASSERT_TRUE(adsInit(bar));
    ads.config = config;
    ads.conversion = 166 << 4;
    TEST_ASSERT_FALSE(getPressure(bar));
    TEST_ASSERT_EQUAL_STRING("PRESS ADC CONFIG", pressureFault());
    TEST_ASSERT_TRUE(pressureFaultRetryable());
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 9.f, bar);
    ads.config = 0x408b;
    TEST_ASSERT_FALSE(getPressure(bar));
  }
  TEST_ASSERT_TRUE(adsInit(bar));
  configBytes = 1;
  ads.conversion = 1166 << 4;
  TEST_ASSERT_FALSE(getPressure(bar));
  TEST_ASSERT_EQUAL_STRING("PRESS I2C READ", pressureFault());
  TEST_ASSERT_EQUAL_FLOAT(0.f, bar);
  ArduinoFakeReset();
}

void test_ads_ignores_unused_comparator_settings() {
  resetPressureTest();
  float bar = 0.f;
  TEST_ASSERT_TRUE(adsInit(bar));
  ads.conversion = 1166 << 4;
  for (uint16_t bits = 0; bits < 32; ++bits) {
    ads.config = 0x4080 | bits;
    TEST_ASSERT_TRUE(getPressure(bar));
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 9.f, bar);
  }
  TEST_ASSERT_EQUAL(1, ads.connectionChecks);
  ArduinoFakeReset();
}

void test_calibration_keeps_zero_span_and_limits_separate() {
  // Synthetic transfer curve only. The same count can represent different
  // pressures on two boards. No running sample can select the calibration.
  constexpr PressureCalibration other{100.f, 100.f};
  TEST_ASSERT_TRUE(other.fitsAdc());
  TEST_ASSERT_TRUE(PRESSURE_CALIBRATION.fitsAdc());
  for (int count = 80; count <= 110; ++count) {
    TEST_ASSERT_TRUE(PRESSURE_CALIBRATION.bar(count) < PRESSURE_MIN_BAR);
    TEST_ASSERT_TRUE(other.bar(count) >= PRESSURE_MIN_BAR);
  }
  TEST_ASSERT_EQUAL_FLOAT(0.f, other.bar(100));
  TEST_ASSERT_EQUAL_FLOAT(9.f, other.bar(1000));
  TEST_ASSERT_EQUAL_FLOAT(PRESSURE_CUTOFF_BAR, other.bar(1200));
  TEST_ASSERT_TRUE(other.bar(0) < PRESSURE_MIN_BAR);
  TEST_ASSERT_FALSE((PressureCalibration{0.f, 100.f}.fitsAdc()));
  TEST_ASSERT_FALSE((PressureCalibration{166.f, 0.f}.fitsAdc()));
  TEST_ASSERT_FALSE((PressureCalibration{166.f, -1.f}.fitsAdc()));
  TEST_ASSERT_FALSE((PressureCalibration{166.f, 160.f}.fitsAdc()));
}

void test_ads_preserves_blackpill_calibration_for_all_valid_counts() {
  resetPressureTest();
  float bar = 0.f;
  TEST_ASSERT_TRUE(adsInit(bar));
  for (int count = -2048; count <= 2047; ++count) {
    ads.conversion = static_cast<uint16_t>(count * 16);
    TEST_ASSERT_TRUE(getPressure(bar));
    // SINGLE_BOARD calibration in release/stm32-blackpill and 5fb28ba.
    TEST_ASSERT_FLOAT_WITHIN(0.00001f, (count - 166) / 111.11f, bar);
  }
  ArduinoFakeReset();
}

void runAllPressureSensorTests(void) {
  RUN_TEST(test_ads_fault_requires_reinitialization);
  RUN_TEST(test_ads_recovers_one_transient_transfer);
  RUN_TEST(test_ads_rejects_stuck_bus);
  RUN_TEST(test_ads_discards_blackpill_prime_and_checks_each_sample);
  RUN_TEST(test_ads_library_error_prevents_publishing_a_sample);
  RUN_TEST(test_ads_accepts_extreme_counts_at_startup);
  RUN_TEST(test_ads_rejects_wrong_config_short_reads_and_malformed_words);
  RUN_TEST(test_ads_rejects_configuration_changes_during_acquisition);
  RUN_TEST(test_ads_ignores_unused_comparator_settings);
  RUN_TEST(test_calibration_keeps_zero_span_and_limits_separate);
  RUN_TEST(test_ads_preserves_blackpill_calibration_for_all_valid_counts);
}
