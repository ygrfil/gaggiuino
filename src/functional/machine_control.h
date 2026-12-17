#ifndef MACHINE_CONTROL_H
#define MACHINE_CONTROL_H

#include <stdint.h>
#include "../eeprom_data/eeprom_data.h"
#include "pressure_controller.h"

constexpr uint32_t MAX_EXTRACTION_MS = 120000;
constexpr uint32_t MAX_HOT_WATER_MS = 120000;
constexpr uint32_t SENSOR_STALE_MS = 250;
constexpr uint32_t SWITCH_RELEASE_MS = 50;
constexpr uint32_t STARTUP_DELAY_MS = 3000;

// One good reading alone cannot restart a paused fill.
class PressureRecovery {
  uint32_t since = 0, lastSample = 0;
  uint32_t interval = STARTUP_DELAY_MS;
  bool pending = false;
  bool qualifying = false;
public:
  void begin(bool pausedFill = false) {
    interval = pausedFill ? SENSOR_STALE_MS : STARTUP_DELAY_MS;
    qualifying = false;
    pending = true;
  }

  // Automatic startup filling is open-loop. Do not start it against the
  // brew ceiling, even if the global cutoff has just cleared.
  bool checkStartupPressure(float raw, float filtered) {
    if (raw < MAX_BREW_PRESSURE_BAR && filtered < MAX_BREW_PRESSURE_BAR) return true;
    begin();
    return false;
  }

  bool waiting(uint32_t now, bool interrupted, bool newSample) {
    if (!pending) return false;
    if (interrupted) qualifying = false;
    else if (newSample) {
      if (!qualifying || now - lastSample >= SENSOR_STALE_MS) since = now;
      lastSample = now;
      qualifying = true;
      if (now - since >= interval) pending = false;
    }
    return pending;
  }
};

// Pressure trapped before opening the group is not a new preinfusion rise.
// Keep the original shot clock and never wait beyond the preinfusion deadline.
class PreinfusionStart {
  float target = 0.f;
  uint32_t deadline = 0;
public:
  enum class State { READY, WAITING, FAILED };

  void reset(const eepromValues_t::profile_t& p) {
    const bool flow = p.preinfusionFlowState;
    deadline = (flow ? p.preinfusionFlowTime : p.preinfusionSec) * 1000UL;
    target = p.preinfusionState && p.preinfusionPressureAbove && deadline
      ? (flow ? p.preinfusionFlowPressureTarget : p.preinfusionBar) : 0.f;
  }

  State update(uint32_t elapsed, float pressure) {
    if (target <= 0.f) return State::READY;
    if (elapsed >= deadline) return State::FAILED;
    if (pressure < target) {
      target = 0.f;
      return State::READY;
    }
    return State::WAITING;
  }
};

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
  enum class State { WAITING, FILLING, PAUSED, READY, FAILED };

  bool paused() const { return state == State::PAUSED; }

  void observe(float previous, float current) {
    const float difference = previous - current;
    settled = difference > -0.02f && difference < 0.001f;
  }

  bool pauseForPressure(uint32_t uptime) {
    if (uptime - fillStarted >= FILL_WINDOW_MS) return false;
    if (paused()) return true;
    if (state != State::FILLING || retried) return false;
    retried = true;
    state = State::PAUSED;
    return true;
  }

  State update(uint32_t uptime, bool allowed, float temperature) {
    if (state == State::FAILED || state == State::READY) return state;
    if (!allowed) {
      cancel();
      return state;
    }
    if (temperature > 85.f) return state = State::READY;
    if (state == State::WAITING) {
      if (uptime < STARTUP_DELAY_MS) return state;
      // The display may still be starting when the boot delay expires.
      // Anchor both thresholds to the first pump command, including across a pause.
      fillStarted = uptime;
    }
    const uint32_t elapsed = uptime - fillStarted;
    if (elapsed >= FILL_WINDOW_MS || (elapsed > 1000 && settled)) return state = State::READY;
    state = State::FILLING;
    return state;
  }

  void cancel() {
    if (state == State::FILLING || paused()) state = State::FAILED;
  }

private:
  static constexpr uint32_t FILL_WINDOW_MS = 5000;
  uint32_t fillStarted = 0;
  State state = State::WAITING;
  bool retried = false;
  bool settled = false;
};

class IdlePressureRelease {
public:
  enum class State { IDLE, RELEASING, FAILED };

  void suspend(uint32_t now) {
    since = now;
    if (state != State::FAILED) state = State::IDLE;
  }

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
