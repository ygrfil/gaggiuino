#pragma once

#include <stdint.h>

// Sensor plausibility limits are in bar. The operating cutoffs are separate.
constexpr float PRESSURE_MIN_BAR = -0.5f;
constexpr float PRESSURE_MAX_BAR = 12.5f;

struct PressureCalibration {
  const float zeroCounts;
  const float countsPerBar;

  constexpr float bar(int16_t counts) const {
    return (counts - zeroCounts) / countsPerBar;
  }

  // Both fault ranges must remain detectable on a signed 12-bit ADS1015.
  constexpr bool fitsAdc() const {
    return countsPerBar > 0.f && zeroCounts + PRESSURE_MIN_BAR * countsPerBar > 0.f &&
           zeroCounts + PRESSURE_MAX_BAR * countsPerBar < 2047.f;
  }
};

// Original Blackpill 0.5–4.5 V, 0–12 bar transfer function. Zero and span
// require independent pressure references. Never infer them from boot samples.
constexpr PressureCalibration PRESSURE_CALIBRATION{166.f, 111.11f};
static_assert(PRESSURE_CALIBRATION.fitsAdc(), "Pressure calibration exceeds ADS1015 range");
