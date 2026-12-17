#pragma once

#include <cmath>
#include <cstdint>
#include <cstdio>

namespace temperature_log {
// MAX31855 D31:18 is a signed count of quarter degrees. Match the
// Adafruit driver's default fault mask, including its treatment of D16.
inline int quarterDegrees(uint32_t frame) {
  const int value = frame >> 18;
  return value & 0x2000 ? value - 0x4000 : value;
}

inline float celsius(uint32_t frame) {
  return frame & 7u ? NAN : quarterDegrees(frame) * 0.25f;
}

// Called only after the existing temperature check rejected the reading.
inline const char* message(uint32_t frame, float raw, float cutoff) {
  switch (frame & 7u) {
    case 1: return "TC OPEN";
    case 2: return "TC SHORT GND";
    case 4: return "TC SHORT VCC";
    case 0:
      if (!std::isfinite(raw)) return "TEMP INVALID";
      return raw >= cutoff ? "TEMP HIGH" : "TEMP LOW";
    default: return "TC MULTIPLE";
  }
}

struct Sample {
  uint32_t ms, frame;
  uint16_t offset, steam, brew;
  uint8_t switches, heater, pump;
};

// Freeze the four seconds preceding the first fault plus its own sample.
// The USB reader can arrive later. Nothing is written to settings flash.
class Trace {
  static constexpr unsigned capacity = 41;
  Sample samples[capacity]{};
  unsigned next = 0, count = 0;
  const char* reason = nullptr;
  unsigned row = 0;
  char line[88]{};
  size_t used = 0, sent = 0;

  int format() {
    if (row == 0) return std::snprintf(line, sizeof(line), "\nTEMP_TRACE BEGIN %s %u\n", reason, count);
    if (row == 1) return std::snprintf(line, sizeof(line),
      "ms,frame_hex,raw_quarter_c,offset_c,steam_c,brew_c,switches,heater,pump_pct\n");
    if (row == count + 2) return std::snprintf(line, sizeof(line), "TEMP_TRACE END\n");
    const Sample& s = samples[(next + capacity - count + row - 2) % capacity];
    return std::snprintf(line, sizeof(line), "%lu,%08lX,%d,%u,%u,%u,%u,%u,%u\n",
      static_cast<unsigned long>(s.ms), static_cast<unsigned long>(s.frame), quarterDegrees(s.frame),
      unsigned(s.offset), unsigned(s.steam), unsigned(s.brew), unsigned(s.switches),
      unsigned(s.heater), unsigned(s.pump));
  }

public:
  void record(const Sample& sample, const char* failure) {
    if (reason) return;
    samples[next] = sample;
    next = (next + 1) % capacity;
    if (count < capacity) ++count;
    reason = failure;
  }

  // Only service this on loops following shutdown. STM32 USBSerial::write
  // waits for space, so bound each write and leave room for an EEPROM error.
  template<class Port>
  void transmit(Port& usb) {
    if (!reason) return;
    if (!usb.dtr()) {
      row = used = sent = 0;
      return;
    }
    if (sent == used && row > count + 2) return;
    const int room = usb.availableForWrite() - 64;
    if (room <= 0) return;
    if (sent == used) {
      const int length = format();
      if (length <= 0 || size_t(length) >= sizeof(line)) return;
      ++row;
      used = length;
      sent = 0;
    }
    const size_t chunk = used - sent < size_t(room) ? used - sent : size_t(room);
    sent += usb.write(reinterpret_cast<const uint8_t*>(line + sent), chunk);
  }
};
}
