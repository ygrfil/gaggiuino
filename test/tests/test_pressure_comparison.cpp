#include <unity.h>
#include "../../src/pressure_diagnostic/comparison.h"

void test_comparison_keeps_low_counts_and_honors_the_display_limit() {
  using namespace pressure_test;
  Comparison stats;
  char text[POPUP_SIZE];
  for (unsigned i = 0; i < PAIRS; ++i)
    stats.record(true, i % 2 ? 90 : 106, true, i % 2 ? 102 : 111);
  TEST_ASSERT_EQUAL(200, stats.pairs);
  TEST_ASSERT_EQUAL(12, stats.maxDifference);
  TEST_ASSERT_EQUAL(90, stats.oldReader.minimum);
  TEST_ASSERT_EQUAL(111, stats.newReader.maximum);
  stats.format(text, 1, false);
  TEST_ASSERT_EQUAL_STRING("1 OLD  98 NEW 107", text);
  stats.format(text, 1, true);
  TEST_ASSERT_EQUAL_STRING("1 LOW O200 N100", text);

  Comparison extremes;
  for (unsigned i = 0; i < PAIRS; ++i) extremes.record(true, -2048, true, -2048);
  extremes.format(text, 2, false);
  TEST_ASSERT_EQUAL_STRING("2 OLD-2048 NEW-2048", text);
  // An oversized field must never display a truncated count.
  extremes.newReader.sum = 1000000 * PAIRS;
  extremes.format(text, 2, false);
  TEST_ASSERT_EQUAL_STRING("ADC SUMMARY ERROR", text);
}

void test_comparison_does_not_average_unmatched_samples() {
  using namespace pressure_test;
  Comparison stats;
  stats.record(false, 0, true, 166);
  stats.record(true, 102, false, 0);
  stats.record(true, 0, true, 0);
  stats.record(true, 166, true, 106);
  TEST_ASSERT_EQUAL(1, stats.pairs);
  TEST_ASSERT_EQUAL(4, stats.attempts);
  TEST_ASSERT_EQUAL(166, stats.oldReader.mean(stats.pairs));
  TEST_ASSERT_EQUAL(106, stats.newReader.mean(stats.pairs));
  char text[POPUP_SIZE];
  stats.format(text, 3, false);
  TEST_ASSERT_EQUAL_STRING("3 ERR O1 N1 Z1", text);
}

void test_watch_distinguishes_recurring_lows_from_a_constant_low() {
  using namespace pressure_test;
  SignalWindow signal;
  const int samples[] = {98, 111, 166, 101, 110, 115, 104};
  for (int count : samples) signal.record(true, count);
  char text[POPUP_SIZE];
  signal.format(text, 0);
  TEST_ASSERT_EQUAL_STRING("MIN 98 MAX 166", text);
  signal.format(text, 1);
  TEST_ASSERT_EQUAL_STRING("LOW 4/7", text);
  signal.format(text, 2);
  TEST_ASSERT_EQUAL_STRING("DROPS 2 RUN 2", text);
  signal.format(text, 3);
  TEST_ASSERT_EQUAL_STRING("HIGH 0 ERR 0", text);

  SignalWindow low;
  for (unsigned i = 0; i < WATCH_SAMPLES; ++i) low.record(true, 100);
  low.format(text, 1);
  TEST_ASSERT_EQUAL_STRING("LOW 1000/1000", text);
  low.format(text, 2);
  TEST_ASSERT_EQUAL_STRING("DROPS 0 RUN 0", text);
}

void test_watch_separates_read_errors_high_counts_and_real_zeros() {
  using namespace pressure_test;
  SignalWindow signal;
  char text[POPUP_SIZE];
  signal.record(false, -2048);
  signal.format(text, 0);
  TEST_ASSERT_EQUAL_STRING("NO ADC DATA", text);
  signal.record(true, 1554);
  signal.record(false, 0);
  signal.record(true, 100);
  signal.record(true, 166);
  signal.record(true, 1555);
  signal.record(true, 100);
  signal.record(true, 166);
  signal.record(true, 0);
  TEST_ASSERT_EQUAL(0, signal.counts.minimum);
  TEST_ASSERT_EQUAL(1555, signal.counts.maximum);
  TEST_ASSERT_EQUAL(3, signal.counts.low);
  TEST_ASSERT_EQUAL(1, signal.drops);
  TEST_ASSERT_EQUAL(1, signal.longestRun);
  signal.format(text, 3);
  TEST_ASSERT_EQUAL_STRING("HIGH 1 ERR 2", text);
}

void test_watch_displays_full_length_runs_and_signed_extremes() {
  using namespace pressure_test;
  SignalWindow signal;
  char text[POPUP_SIZE];
  for (unsigned i = 0; i < WATCH_SAMPLES; ++i) signal.record(true, 166);
  signal.format(text, 2);
  TEST_ASSERT_EQUAL_STRING("DROPS 0 RUN 1000", text);
  SignalWindow extremes;
  extremes.record(true, -2048);
  extremes.record(true, 2047);
  extremes.format(text, 0);
  TEST_ASSERT_EQUAL_STRING("MIN -2048 MAX 2047", text);
}

void runAllPressureComparisonTests() {
  RUN_TEST(test_comparison_keeps_low_counts_and_honors_the_display_limit);
  RUN_TEST(test_comparison_does_not_average_unmatched_samples);
  RUN_TEST(test_watch_distinguishes_recurring_lows_from_a_constant_low);
  RUN_TEST(test_watch_separates_read_errors_high_counts_and_real_zeros);
  RUN_TEST(test_watch_displays_full_length_runs_and_signed_extremes);
}
