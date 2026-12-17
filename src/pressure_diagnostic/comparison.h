#pragma once

#include <stdint.h>
#include <stdio.h>
#include "../peripherals/pressure_calibration.h"

namespace pressure_test {
constexpr unsigned PAIRS = 200;
constexpr unsigned PASSES = 3;
constexpr unsigned WATCH_SAMPLES = 1000;
constexpr unsigned WATCH_PAGES = 4;
constexpr size_t POPUP_SIZE = 21; // popupMSG.t0 allows 20 characters.

struct Stats {
  int minimum = 2047, maximum = -2048;
  int32_t sum = 0;
  unsigned low = 0;

  float add(int value) {
    if (value < minimum) minimum = value;
    if (value > maximum) maximum = value;
    sum += value;
    const float bar = PRESSURE_CALIBRATION.bar(value);
    if (bar < PRESSURE_MIN_BAR) ++low;
    return bar;
  }

  int mean(unsigned count) const {
    if (!count) return 0;
    const int n = static_cast<int>(count);
    return (sum + (sum < 0 ? -n / 2 : n / 2)) / n;
  }
};

// Observe the checked reader alone. A failed transfer breaks continuity
// without contributing a fictitious zero to the range or the drop count.
struct SignalWindow {
  Stats counts;
  unsigned attempts = 0, errors = 0, high = 0, drops = 0;
  unsigned run = 0, longestRun = 0;

  void record(bool ok, int value) {
    ++attempts;
    if (!ok) {
      ++errors;
      run = 0;
      return;
    }
    const float bar = counts.add(value);
    if (bar < PRESSURE_MIN_BAR) {
      if (run) ++drops;
      run = 0;
    } else if (bar > PRESSURE_MAX_BAR) {
      ++high;
      run = 0;
    } else {
      ++run;
      if (run > longestRun) longestRun = run;
    }
  }

  void format(char (&text)[POPUP_SIZE], unsigned page) const {
    if (page == 0) {
      if (attempts == errors) snprintf(text, sizeof(text), "NO ADC DATA");
      else snprintf(text, sizeof(text), "MIN %d MAX %d", counts.minimum, counts.maximum);
    } else if (page == 1) {
      snprintf(text, sizeof(text), "LOW %u/%u", counts.low, attempts);
    } else if (page == 2) {
      snprintf(text, sizeof(text), "DROPS %u RUN %u", drops, longestRun);
    } else {
      snprintf(text, sizeof(text), "HIGH %u ERR %u", high, errors);
    }
  }
};

struct Comparison {
  Stats oldReader, newReader;
  unsigned attempts = 0, pairs = 0, oldErrors = 0, newErrors = 0, ambiguousZeros = 0;
  int maxDifference = 0;
  char setup[POPUP_SIZE] = "OK";

  void record(bool oldOk, int oldCount, bool newOk, int newCount) {
    ++attempts;
    if (!oldOk) ++oldErrors;
    if (!newOk) ++newErrors;
    // ADS1X15 0.3.7 also returns zero for a short read. Do not mix
    // unmatched readings into either mean.
    if (oldOk && oldCount == 0) ++ambiguousZeros;
    if (!oldOk || !newOk || oldCount == 0) return;
    ++pairs;
    oldReader.add(oldCount);
    newReader.add(newCount);
    const int diff = oldCount > newCount ? oldCount - newCount : newCount - oldCount;
    if (diff > maxDifference) maxDifference = diff;
  }

  void format(char (&text)[POPUP_SIZE], unsigned pass, bool lows) const {
    if (pairs != PAIRS) {
      snprintf(text, sizeof(text), "%u ERR O%u N%u Z%u", pass, oldErrors, newErrors, ambiguousZeros);
    } else if (lows) {
      snprintf(text, sizeof(text), "%u LOW O%u N%u", pass, oldReader.low, newReader.low);
    } else {
      const int length = snprintf(text, sizeof(text), "%u OLD%4d NEW%4d",
                                  pass, oldReader.mean(pairs), newReader.mean(pairs));
      if (length < 0 || static_cast<size_t>(length) >= sizeof(text))
        snprintf(text, sizeof(text), "ADC SUMMARY ERROR");
    }
  }
};
}
