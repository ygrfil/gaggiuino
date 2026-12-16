#ifndef MACHINE_CONTROL_H
#define MACHINE_CONTROL_H

#include <stdint.h>

constexpr uint32_t MAX_EXTRACTION_MS = 120000;
constexpr uint32_t MAX_HOT_WATER_MS = 120000;
constexpr uint32_t SENSOR_STALE_MS = 250;

// Follow the physical input, including while the LCD changes pages or the
// operator uses both switches for hot water. Only release resets the timer.
class SwitchTimer {
  bool held = false;
  uint32_t started = 0;
public:
  bool active() const { return held; }

  bool expired(bool active, uint32_t now, uint32_t limit) {
    if (active && !held) started = now;
    held = active;
    return held && now - started >= limit;
  }
};

class BoilerFill {
public:
  enum class State { WAITING, FILLING, READY, FAILED };

  State update(uint32_t uptime, bool allowed, float temperature, float rawPressure, float pressure, bool newSample) {
    if (state == State::WAITING) {
      if (!allowed) return state;
      if (temperature > 85.f) return state = State::READY;
      if (uptime < 3000) return state;
      start = uptime;
      initial = rawPressure;
      previous = pressure;
      return state = State::FILLING;
    }
    if (state != State::FILLING) return state;

    // Five seconds maximum from the first pump command, independent of how
    // long the splash page was visible. A timeout is not evidence of a fill.
    const uint32_t elapsed = uptime - start;
    if (!allowed || elapsed >= 5000) return state = State::FAILED;
    if (newSample) {
      if (rawPressure > initial + 0.02f) responded = true;
      const float change = pressure - previous;
      previous = pressure;
      if (elapsed >= 1000 && responded && change > -0.001f && change < 0.02f) {
        state = State::READY;
      }
    }
    return state;
  }

  void cancel() {
    if (state == State::FILLING) state = State::FAILED;
  }

private:
  State state = State::WAITING;
  uint32_t start = 0;
  float initial = 0.f;
  float previous = 0.f;
  bool responded = false;
};

class IdlePressureRelease {
public:
  enum class State { IDLE, RELEASING, FAILED };

  State update(uint32_t now, bool idle, float temperature, float pressure) {
    if (pressure < 0.7f) state = State::IDLE;
    if (state == State::FAILED) return state;
    if (!idle || temperature >= 100.f || pressure < 0.7f) {
      since = now;
      return state = State::IDLE;
    }
    if (state == State::IDLE && now - since >= 30000) {
      since = now;
      state = State::RELEASING;
    }
    if (state == State::RELEASING && now - since >= 3000) state = State::FAILED;
    return state;
  }

private:
  State state = State::IDLE;
  uint32_t since = 0;
};

#endif
