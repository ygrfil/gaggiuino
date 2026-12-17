#include <unity.h>
#include <string>
#include "../../src/peripherals/temperature_diagnostics.h"

namespace temperature_diagnostics_tests {
using namespace temperature_log;

void test_temperature_frame_matches_all_signed_max31855_codes() {
  for (int quarters = -8192; quarters < 8192; ++quarters) {
    const uint32_t frame = (uint32_t(quarters) << 18) | 0x0190u;
    TEST_ASSERT_EQUAL_FLOAT(quarters * 0.25f, celsius(frame));
    // Keep the original Adafruit fault mask. D16 alone is not a new veto.
    TEST_ASSERT_EQUAL_FLOAT(quarters * 0.25f, celsius(frame | 0x10000u));
  }
}

void test_temperature_diagnostics_label_the_rejected_frame() {
  const char* expected[] = {"TEMP INVALID", "TC OPEN", "TC SHORT GND", "TC MULTIPLE",
                            "TC SHORT VCC", "TC MULTIPLE", "TC MULTIPLE", "TC MULTIPLE"};
  TEST_ASSERT_EQUAL_STRING(expected[0], message(0, NAN, 170.f));
  for (unsigned flags = 1; flags <= 7; ++flags) {
    const uint32_t frame = (680u << 18) | 0x10000u | flags;
    TEST_ASSERT_TRUE(std::isnan(celsius(frame)));
    TEST_ASSERT_EQUAL_STRING(expected[flags], message(frame, celsius(frame), 170.f));
  }
  TEST_ASSERT_EQUAL_STRING("TEMP HIGH", message(680u << 18, 170.f, 170.f));
  TEST_ASSERT_EQUAL_STRING("TEMP LOW", message(28u << 18, 7.f, 170.f));
}

struct TestPort {
  bool attached = false;
  int room = 0;
  size_t limit = 0;
  unsigned writes = 0;
  std::string bytes;

  bool dtr() const { return attached; }
  int availableForWrite() const { return room; }
  size_t write(const uint8_t* src, size_t count) {
    ++writes;
    TEST_ASSERT_TRUE(int(count) <= room - 64);
    if (count > limit) count = limit;
    bytes.append(reinterpret_cast<const char*>(src), count);
    return count;
  }
};

void test_temperature_trace_freezes_on_first_fault_and_replays_nonblocking() {
  Trace trace;
  TestPort port;
  port.attached = true;
  port.room = 127;
  for (unsigned n = 0; n < 45; ++n) {
    trace.record({n * 100, 640u << 18, 7, 155, 93, 2, 1, 3}, nullptr);
    trace.transmit(port);
  }
  TEST_ASSERT_EQUAL_UINT(0, port.writes);
  trace.record({4500, 0x00010001, 7, 155, 93, 2, 1, 3}, "TC OPEN");
  trace.record({4600, 680u << 18, 7, 155, 93, 2, 0, 0}, "TEMP HIGH");
  port.room = 64;
  trace.transmit(port);
  TEST_ASSERT_EQUAL_UINT(0, port.writes);
  port.room = 127;
  trace.transmit(port); // A zero-byte write must return immediately.
  TEST_ASSERT_EQUAL_UINT(1, port.writes);
  port.limit = 4;
  trace.transmit(port);
  TEST_ASSERT_EQUAL_STRING("\nTEM", port.bytes.c_str());
  port.attached = false;
  trace.transmit(port);
  port.bytes.clear();
  port.attached = true;
  for (int n = 0; n < 3000; ++n) {
    port.room = 63 + (n % 11);
    trace.transmit(port);
  }
  std::string expected = "\nTEMP_TRACE BEGIN TC OPEN 41\n"
    "ms,frame_hex,raw_quarter_c,offset_c,steam_c,brew_c,switches,heater,pump_pct\n";
  for (int n = 5; n < 45; ++n)
    expected += std::to_string(n * 100) + ",0A000000,640,7,155,93,2,1,3\n";
  expected += "4500,00010001,0,7,155,93,2,1,3\nTEMP_TRACE END\n";
  TEST_ASSERT_EQUAL_STRING(expected.c_str(), port.bytes.c_str());
}

void test_temperature_trace_includes_fault_even_without_earlier_samples() {
  Trace trace;
  trace.record({UINT32_MAX, 680u << 18, 7, 155, 93, 0, 0, 0}, "TEMP HIGH");
  TestPort port;
  port.attached = true;
  port.room = 127;
  port.limit = 63;
  for (int i = 0; i < 10; ++i) trace.transmit(port);
  TEST_ASSERT_EQUAL_STRING("\nTEMP_TRACE BEGIN TEMP HIGH 1\n"
    "ms,frame_hex,raw_quarter_c,offset_c,steam_c,brew_c,switches,heater,pump_pct\n"
    "4294967295,0AA00000,680,7,155,93,0,0,0\nTEMP_TRACE END\n", port.bytes.c_str());
}
}

void runAllTemperatureDiagnosticsTests() {
  using namespace temperature_diagnostics_tests;
  RUN_TEST(test_temperature_frame_matches_all_signed_max31855_codes);
  RUN_TEST(test_temperature_diagnostics_label_the_rejected_frame);
  RUN_TEST(test_temperature_trace_freezes_on_first_fault_and_replays_nonblocking);
  RUN_TEST(test_temperature_trace_includes_fault_even_without_earlier_samples);
}
