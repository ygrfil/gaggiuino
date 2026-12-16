#ifndef DESCALE_H
#define DESCALE_H

#include <stdint.h>

// Both programs are clocked from the brew-switch edge. Releasing it cancels
// immediately. No stage depends on how quickly the main loop runs.
struct MaintenanceStep {
  uint8_t power = 0;
  uint8_t progress = 0;
  const char* stopReason = nullptr;
};

inline MaintenanceStep descaleStep(uint32_t elapsed) {
  constexpr uint32_t cycleMs = 103400;
  const uint32_t phase = elapsed % cycleMs;
  const uint32_t progress = 3 * (elapsed / cycleMs) + (phase >= 30000) + (phase >= 90000);
  if (progress >= 100) return {0, 100, "FINISHED"};
  const uint8_t cycle = static_cast<uint8_t>(progress);
  if (phase < 30000) return {10, cycle};
  if (phase < 90000) return {0, cycle};
  if (phase < 100000) return {30, cycle};

  // Pulse the pump through the wand. Keep the brew solenoid closed throughout.
  const uint32_t pulse = phase - 100000;
  const bool pause = (pulse >= 1000 && pulse < 1200) || (pulse >= 2200 && pulse < 2400);
  return {static_cast<uint8_t>(pause ? 0 : 100), cycle};
}

class Backflush {
  uint32_t cyclingSince = 0;
public:
  MaintenanceStep update(uint32_t elapsed, float pressure) {
    if (!cyclingSince) {
      if (elapsed >= 10000) return {0, 0, "NO FLUSH PRESSURE"};
      if (elapsed < 7000 || pressure <= 5.f) return {100};
      cyclingSince = elapsed;
    }
    // A pressure drop during an off period must not restart priming.
    const uint32_t phase = (elapsed - cyclingSince) / 5000;
    if (phase >= 11) return {0, 0, "FINISHED"};
    return {static_cast<uint8_t>(phase % 2 ? 100 : 0)};
  }
};

void applyMaintenanceStep(const MaintenanceStep& step, bool descale);

#endif
