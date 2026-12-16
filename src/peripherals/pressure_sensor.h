#ifndef PRESSURE_SENSOR_H
#define PRESSURE_SENSOR_H

constexpr float PRESSURE_MIN_BAR = -0.5f;
constexpr float PRESSURE_CUTOFF_BAR = 11.f;

// Initialize or recover only while the pump and heaters are off.
bool adsInit(void);
// On failure leave bar unchanged and require an explicit adsInit() retry.
bool getPressure(float& bar);

#endif
