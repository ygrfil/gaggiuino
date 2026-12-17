#ifndef PRESSURE_SENSOR_H
#define PRESSURE_SENSOR_H

#include <stdint.h>
#include "pressure_calibration.h"

constexpr uint32_t PRESSURE_SAMPLE_MS = 10;
constexpr float PRESSURE_CUTOFF_BAR = 11.f;

// Initialize or recheck the running ADC only with outputs off.
bool adsInit(float& bar);
// Both calls leave bar unchanged on failure. Transport errors may be retried on subsequent sample ticks.
// Supplying recovered enables one immediate transfer retry and reports its cause.
bool getPressure(float& bar, const char** recovered = nullptr);
const char* pressureFault();
bool pressureTransportFailed();
// Whether an interrupted startup fill may wait for an outputs-off recheck.
bool pressureFaultRetryable();
// Minimum time from a failed sample to an outputs-off retry.
uint32_t pressureRetryDelayMs();

#ifdef PRESSURE_DIAGNOSTIC
// Isolated bench image only. No pressure range filtering or actuator control.
bool readDiagnosticCounts(int16_t& counts);

#ifdef STARTUP_LOGGER
// One attempted read. Missing words are distinct from an actual zero.
struct PressureReadTrace {
  uint16_t conversion, config;
  bool haveConversion, haveConfig;
};
extern PressureReadTrace pressureTrace;
#endif
#endif

#endif
