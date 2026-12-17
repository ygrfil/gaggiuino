#include <unity.h>
#include <string>
#include "../../src/pressure_diagnostic/startup_trace.h"

namespace startup_trace_tests {
using namespace startup_log;

void test_startup_trace_decodes_signed_checked_and_watch_samples() {
  const struct {
    uint16_t word;
    int count;
    const char *reason;
    Result expected;
  } cases[] = {
    {0x8000, -2048, "PRESS ADC LOW -2048", Result::LOW_COUNT},
    {0xfff0, -1, "PRESS ADC LOW -1", Result::LOW_COUNT},
    {0x0000, 0, "PRESS ADC LOW 0", Result::LOW_COUNT},
    {0x06e0, 110, "PRESS ADC LOW 110", Result::LOW_COUNT},
    {0x06f0, 111, nullptr, Result::OK},
    {0x6120, 1554, nullptr, Result::OK},
    {0x6130, 1555, "PRESS ADC HIGH 1555", Result::HIGH_COUNT},
    {0x7ff0, 2047, "PRESS ADC HIGH 2047", Result::HIGH_COUNT}
  };
  for (const auto &c : cases) {
    const Result checked = classify(!c.reason, c.reason, true, c.word);
    TEST_ASSERT_TRUE(checked == c.expected);
    // The independent watch returns success even for out-of-range counts.
    TEST_ASSERT_TRUE(classify(true, nullptr, true, c.word) == c.expected);
    const Sample s{1, 2, c.word, 0x408b, Method::READ, checked, true, true};
    TEST_ASSERT_TRUE(s.hasCount());
    TEST_ASSERT_EQUAL_INT(c.count, s.count());
  }
}

void test_startup_trace_never_counts_failed_or_incomplete_reads() {
  const struct {
    const char *reason;
    Result expected;
  } errors[] = {
    {"PRESS ADC INIT", Result::INIT},
    {"PRESS I2C BUS", Result::BUS},
    {"PRESS I2C WRITE", Result::WRITE},
    {"PRESS I2C READ", Result::READ},
    {"PRESS ADC CONFIG", Result::CONFIG},
    {"PRESS ADC DATA", Result::DATA},
    {"PRESS ADC LOW", Result::UNKNOWN},
    {nullptr, Result::UNKNOWN}
  };
  for (const auto &e : errors) {
    TEST_ASSERT_TRUE(classify(false, e.reason, true, 0x0a60) == e.expected);
    const Sample s{0, 1, 0x0a60, 0x408b, Method::READ, e.expected, true, true};
    TEST_ASSERT_FALSE(s.hasCount());
  }
  TEST_ASSERT_TRUE(classify(true, nullptr, false, 0x0a60) == Result::UNKNOWN);
  TEST_ASSERT_TRUE(classify(false, "PRESS ADC LOW 0", false, 0) == Result::UNKNOWN);
  TEST_ASSERT_TRUE(classify(true, nullptr, true, 0x0a61) == Result::UNKNOWN);

  Trace trace;
  trace.sample({1, 7, 0x0a60, 0x408b, Method::WATCH, Result::OK, true, true});
  trace.sample({2, 7, 0x0a60, 0x408b, Method::WATCH, Result::READ, false, false});
  trace.sample({3, 7, 0, 0x408b, Method::WATCH, Result::LOW_COUNT, true, true});
  trace.sample({4, 7, 0x7ff0, 0x428b, Method::WATCH, Result::CONFIG, true, true});
  trace.sample({5, 7, 0x0a61, 0x408b, Method::WATCH, Result::DATA, true, true});
  Line line;
  trace.format(2, line);
  TEST_ASSERT_EQUAL_STRING("SIGNAL,1,0,3,0,1\n", line);
  trace.format(4, line);
  TEST_ASSERT_EQUAL_STRING("A,2,7,WATCH,I2C_READ,-,-,-\n", line);
  trace.format(5, line);
  TEST_ASSERT_EQUAL_STRING("A,3,7,WATCH,LOW,0000,408B,0\n", line);
  trace.format(6, line);
  TEST_ASSERT_EQUAL_STRING("A,4,7,WATCH,ADC_CONFIG,7FF0,428B,-\n", line);
  trace.format(7, line);
  TEST_ASSERT_EQUAL_STRING("A,5,7,WATCH,ADC_DATA,0A61,408B,-\n", line);
}

void test_startup_trace_full_buffers_keep_first_records_and_count_losses() {
  Trace trace;
  for (unsigned i = 0; i < MAX_SAMPLES; ++i)
    trace.sample({i, 1, 0x0a60, 0x408b, Method::READ, Result::OK, true, true});
  for (unsigned i = 0; i < MAX_EVENTS; ++i) trace.event(i, "LCD", 7);
  TEST_ASSERT_EQUAL_UINT(0, trace.lostSamples);
  TEST_ASSERT_EQUAL_UINT(0, trace.lostEvents);
  trace.sample({UINT32_MAX, 1, 0, 0x408b, Method::READ, Result::LOW_COUNT, true, true});
  trace.event(UINT32_MAX, "LATE", 8);
  trace.event(UINT32_MAX, "LATE", 9);
  TEST_ASSERT_EQUAL_UINT(MAX_SAMPLES + MAX_EVENTS + 3, trace.rows());
  TEST_ASSERT_EQUAL_UINT(MAX_SAMPLES, trace.sampleCount);
  TEST_ASSERT_EQUAL_UINT(MAX_EVENTS, trace.eventCount);
  TEST_ASSERT_EQUAL_UINT(1, trace.lostSamples);
  TEST_ASSERT_EQUAL_UINT(2, trace.lostEvents);
  TEST_ASSERT_EQUAL_UINT(0, trace.samples[0].atUs);
  TEST_ASSERT_EQUAL_UINT(MAX_SAMPLES - 1, trace.samples[MAX_SAMPLES - 1].atUs);
  TEST_ASSERT_EQUAL_UINT(MAX_EVENTS - 1, trace.events[MAX_EVENTS - 1].atUs);
  Line line, expected;
  trace.format(1, line);
  std::snprintf(expected, sizeof(expected), "TOTAL,%u,%u,1,2\n", MAX_SAMPLES, MAX_EVENTS);
  TEST_ASSERT_EQUAL_STRING(expected, line);
  trace.format(2, line);
  std::snprintf(expected, sizeof(expected), "SIGNAL,0,0,0,0,%u\n", MAX_SAMPLES);
  TEST_ASSERT_EQUAL_STRING(expected, line);
  trace.format(3 + MAX_SAMPLES, line);
  TEST_ASSERT_EQUAL_STRING("E,0,LCD,7\n", line);
  TEST_ASSERT_EQUAL_INT(-1, trace.format(trace.rows(), line));
}

void test_startup_trace_crc32_known_vector() {
  const uint32_t first = updateCrc(UINT32_MAX, "1234", 4);
  TEST_ASSERT_EQUAL_HEX32(0xcbf43926u, ~updateCrc(first, "56789", 5));
}

struct TracePort {
  std::string bytes;
  int room = 0;
  size_t limit = 0;
  unsigned writes = 0;
  bool exceededRoom = false;

  int availableForWrite() const { return room; }
  size_t write(const uint8_t *data, size_t count) {
    ++writes;
    if (count > static_cast<size_t>(room) || count > 63) exceededRoom = true;
    if (count > limit) count = limit;
    bytes.append(reinterpret_cast<const char *>(data), count);
    return count;
  }
};

void test_startup_trace_replays_complete_frame_after_partial_writes_and_reset() {
  Trace trace;
  trace.resetFlags = 0x24000000;
  trace.durationUs = 20000000;
  trace.lcdBytes = 37;
  trace.sample({10, 845, 0x0a60, 0x408b, Method::INIT, Result::OK, true, true});
  trace.sample({200, 7, 0, 0x408b, Method::READ, Result::LOW_COUNT, true, true});
  trace.sample({304, 91, 0x0a60, 0x408b, Method::RETRY, Result::READ, true, false});
  trace.event(145, "LCD", -1);
  // Independent CRC-32 fixture covers only the seven LF-terminated payload rows.
  constexpr char expected[] =
    "\nGAGGIUINO_BENCH_V1 BEGIN\n"
    "META,BLACKPILL_F411CE,STARTUP_LOGGER_1,OUTPUTS_OFF,24000000,20000000,37\n"
    "TOTAL,3,1,0,0\n"
    "SIGNAL,1,0,1,1,1\n"
    "A,10,845,INIT,OK,0A60,408B,166\n"
    "A,200,7,READ,LOW,0000,408B,0\n"
    "A,304,91,RETRY,I2C_READ,0A60,-,-\n"
    "E,145,LCD,-1\n"
    "GAGGIUINO_BENCH_V1 END 7 111F673B\n";

  Replay replay;
  TracePort port;
  TEST_ASSERT_FALSE(replay.step(port, trace));
  TEST_ASSERT_EQUAL_UINT(0, port.writes);
  port.room = 127;
  TEST_ASSERT_FALSE(replay.step(port, trace)); // USB accepted zero bytes.
  TEST_ASSERT_TRUE(port.bytes.empty());
  port.limit = 5;
  for (int i = 0; i < 10; ++i) TEST_ASSERT_FALSE(replay.step(port, trace));
  TEST_ASSERT_TRUE(port.bytes.find("META,") != std::string::npos);
  TEST_ASSERT_TRUE(port.bytes.back() != '\n');
  const size_t interrupted = port.bytes.size();

  replay.reset();
  bool done = false;
  for (unsigned i = 0; !done && i < 1000; ++i) {
    port.room = i % 11;
    port.limit = i % 5;
    done = replay.step(port, trace);
  }
  TEST_ASSERT_TRUE(done);
  TEST_ASSERT_TRUE(replay.step(port, trace));
  TEST_ASSERT_FALSE(port.exceededRoom);
  TEST_ASSERT_EQUAL_STRING(expected, port.bytes.c_str() + interrupted);
}
}

void runAllStartupTraceTests() {
  using namespace startup_trace_tests;
  RUN_TEST(test_startup_trace_decodes_signed_checked_and_watch_samples);
  RUN_TEST(test_startup_trace_never_counts_failed_or_incomplete_reads);
  RUN_TEST(test_startup_trace_full_buffers_keep_first_records_and_count_losses);
  RUN_TEST(test_startup_trace_crc32_known_vector);
  RUN_TEST(test_startup_trace_replays_complete_frame_after_partial_writes_and_reset);
}
