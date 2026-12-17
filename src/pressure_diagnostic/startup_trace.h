#pragma once

#include <cstdio>
#include <cstring>
#include "comparison.h"
#include "../peripherals/pressure_sensor.h"

namespace startup_log {
constexpr uint32_t CHECKED_MS = 10000;
constexpr uint32_t CAPTURE_MS = 20000;
constexpr unsigned MAX_SAMPLES = CAPTURE_MS / PRESSURE_SAMPLE_MS + 2;
constexpr unsigned MAX_EVENTS = 640;
constexpr size_t LINE_SIZE = 160;
using Line = char[LINE_SIZE];

enum class Result : uint8_t { OK, LOW_COUNT, HIGH_COUNT, INIT, BUS, WRITE, READ, CONFIG, DATA, UNKNOWN };
enum class Method : uint8_t { INIT, READ, RETRY, WATCH };

inline Result classify(bool ok, const char *reason, bool haveBoth, uint16_t word) {
  // The range-fault text is mutable. Classify it before another attempt.
  if (!ok) {
    if (!reason) return Result::UNKNOWN;
    if (!std::strcmp(reason, "PRESS ADC INIT")) return Result::INIT;
    if (!std::strcmp(reason, "PRESS I2C BUS")) return Result::BUS;
    if (!std::strcmp(reason, "PRESS I2C WRITE")) return Result::WRITE;
    if (!std::strcmp(reason, "PRESS I2C READ")) return Result::READ;
    if (!std::strcmp(reason, "PRESS ADC CONFIG")) return Result::CONFIG;
    if (!std::strcmp(reason, "PRESS ADC DATA")) return Result::DATA;
    if (std::strncmp(reason, "PRESS ADC LOW ", 14) && std::strncmp(reason, "PRESS ADC HIGH ", 15))
      return Result::UNKNOWN;
  }
  if (!haveBoth || (word & 15)) return Result::UNKNOWN;
  const float bar = PRESSURE_CALIBRATION.bar(static_cast<int16_t>(word) / 16);
  if (bar < PRESSURE_MIN_BAR) return Result::LOW_COUNT;
  if (bar > PRESSURE_MAX_BAR) return Result::HIGH_COUNT;
  return ok ? Result::OK : Result::UNKNOWN;
}

struct Sample {
  uint32_t atUs, durationUs;
  uint16_t word, config;
  Method method;
  Result result;
  bool haveWord, haveConfig;

  bool hasCount() const {
    return result == Result::OK || result == Result::LOW_COUNT || result == Result::HIGH_COUNT;
  }
  int count() const { return static_cast<int16_t>(word) / 16; }

  int format(Line &line) const {
    static const char *const methods[] = {"INIT","READ","RETRY","WATCH"};
    static const char *const results[] = {"OK","LOW","HIGH","ADC_INIT","I2C_BUS","I2C_WRITE",
                                         "I2C_READ","ADC_CONFIG","ADC_DATA","UNKNOWN"};
    char raw[5] = "-", cfg[5] = "-", value[7] = "-";
    if (haveWord) std::snprintf(raw, sizeof(raw), "%04X", unsigned(word));
    if (haveConfig) std::snprintf(cfg, sizeof(cfg), "%04X", unsigned(config));
    if (hasCount()) std::snprintf(value, sizeof(value), "%d", count());
    return std::snprintf(line, sizeof(line), "A,%lu,%lu,%s,%s,%s,%s,%s\n",
      static_cast<unsigned long>(atUs), static_cast<unsigned long>(durationUs),
      methods[unsigned(method)], results[unsigned(result)], raw, cfg, value);
  }
};

struct Event {
  uint32_t atUs;
  const char *name;  // Static literals only. Never retain display strings.
  int32_t value;
};

struct Trace {
  Sample samples[MAX_SAMPLES]{};
  Event events[MAX_EVENTS]{};
  unsigned sampleCount = 0, eventCount = 0, lostSamples = 0, lostEvents = 0;
  uint32_t resetFlags = 0, durationUs = 0, lcdBytes = 0;

  void sample(const Sample &s) {
    if (sampleCount == MAX_SAMPLES) { ++lostSamples; return; }
    samples[sampleCount++] = s;
  }

  void event(uint32_t atUs, const char *name, int32_t value) {
    if (eventCount == MAX_EVENTS) { ++lostEvents; return; }
    events[eventCount++] = {atUs, name, value};
  }

  unsigned rows() const { return 3 + sampleCount + eventCount; }

  int format(unsigned index, Line &line) const {
    if (index == 0) return std::snprintf(line, sizeof(line),
      "META,BLACKPILL_F411CE,STARTUP_LOGGER_1,OUTPUTS_OFF,%08lX,%lu,%lu\n",
      static_cast<unsigned long>(resetFlags), static_cast<unsigned long>(durationUs),
      static_cast<unsigned long>(lcdBytes));
    if (index == 1) return std::snprintf(line, sizeof(line), "TOTAL,%u,%u,%u,%u\n",
      sampleCount, eventCount, lostSamples, lostEvents);
    if (index == 2) {
      // Calculate offline so the fixed sample buffers stay in zero-initialized RAM.
      pressure_test::SignalWindow signal;
      for (unsigned i = 0; i < sampleCount; ++i)
        signal.record(samples[i].hasCount(), samples[i].count());
      return std::snprintf(line, sizeof(line), "SIGNAL,%u,%u,%u,%u,%u\n",
        signal.counts.low, signal.high, signal.errors, signal.drops, signal.longestRun);
    }
    index -= 3;
    if (index < sampleCount) return samples[index].format(line);
    index -= sampleCount;
    if (index >= eventCount) return -1;
    const auto &ev = events[index];
    return std::snprintf(line, sizeof(line), "E,%lu,%s,%ld\n",
      static_cast<unsigned long>(ev.atUs), ev.name, static_cast<long>(ev.value));
  }
};

// Standard reflected CRC-32, computed over payload bytes including each LF.
inline uint32_t updateCrc(uint32_t crc, const char *data, size_t length) {
  for (size_t i = 0; i < length; ++i) {
    crc ^= static_cast<uint8_t>(data[i]);
    for (int bit = 0; bit < 8; ++bit)
      crc = (crc >> 1) ^ ((crc & 1u) ? 0xedb88320u : 0u);
  }
  return crc;
}

class Replay {
  Line line{};
  size_t used = 0, sent = 0;
  unsigned next = 0;
  uint32_t crc = UINT32_MAX;

public:
  void reset() {
    next = used = sent = 0;
    crc = UINT32_MAX;
  }

  // The leading LF separates a new frame from a previously interrupted line.
  // Never wait for room or discard a partial write on a slow USB connection.
  template<class Port>
  bool step(Port &port, const Trace &trace) {
    if (sent == used) {
      if (next > trace.rows() + 1) return true;
      int length;
      if (next == 0) length = std::snprintf(line, sizeof(line), "\nGAGGIUINO_BENCH_V1 BEGIN\n");
      else if (next <= trace.rows()) length = trace.format(next - 1, line);
      else length = std::snprintf(line, sizeof(line), "GAGGIUINO_BENCH_V1 END %u %08lX\n",
                                  trace.rows(), static_cast<unsigned long>(~crc));
      if (length <= 0 || size_t(length) >= sizeof(line)) return true; // No trailer on a formatting error.
      if (next && next <= trace.rows()) crc = updateCrc(crc, line, length);
      ++next;
      used = length;
      sent = 0;
    }
    const int room = port.availableForWrite();
    if (room <= 0) return false;
    size_t chunk = used - sent;
    if (chunk > size_t(room)) chunk = room;
    if (chunk > 63) chunk = 63;
    sent += port.write(reinterpret_cast<const uint8_t *>(line + sent), chunk);
    return false;
  }
};
}
