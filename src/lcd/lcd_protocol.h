#pragma once

#include <cmath>
#include <cstdint>
#include <cstdio>
#include "../eeprom_data/eeprom_data.h"

enum class NextionPage: uint8_t {
  /* 00 */ Home,
  /* 01 */ BrewPreinfusion,
  /* 02 */ BrewSoak,
  /* 03 */ BrewProfiling,
  /* 04 */ BrewManual,
  /* 05 */ Flush,
  /* 06 */ Descale,
  /* 07 */ SettingsBoiler,
  /* 08 */ SettingsSystem,
  /* 09 */ BrewGraph,
  /* 0A */ BrewMore,
  /* 0B */ ShotSettings,
  /* 0C */ BrewTransitionProfile,
  /* 0D */ GraphPreview,
  /* 0E */ KeyboardNumeric,
  /* 0F */ Led,
  Unknown = 0xff
};

namespace lcd {
inline uint32_t pumpCalibrationUnits(float value) {
  return static_cast<uint32_t>(std::lround(value * 10000.f));
}

// Messages are firmware string literals. Keep the first pending fault of each
// kind and the most recent save result. Ordinary status updates can be dropped.
enum class Notice { Temperature, Pressure, Settings, Status };

class PopupQueue {
  const char* pending[static_cast<unsigned>(Notice::Status)]{};
  uint32_t last = 0;
public:
  const char* next(uint32_t now, const char* text = nullptr, Notice kind = Notice::Status) {
    if (kind != Notice::Status) {
      auto& slot = pending[static_cast<unsigned>(kind)];
      if (!slot || kind == Notice::Settings) slot = text;
      text = nullptr;
    }
    if (now - last <= 1150) return nullptr;
    for (auto& slot : pending) {
      if (!slot) continue;
      text = slot;
      slot = nullptr;
      break;
    }
    if (text) last = now;
    return text;
  }
};

// sendme reports the page directory order in nextion-lcd.HMI/main.HMI.
// The #P page events use a different numbering scheme. Splash, popup and
// keyboards have no stable operating mode, so wait for an ordinary page.
inline NextionPage protocolPage(uint8_t id) {
  static constexpr NextionPage pages[] = {
    NextionPage::Unknown, NextionPage::Home, NextionPage::BrewPreinfusion,
    NextionPage::BrewSoak, NextionPage::BrewProfiling, NextionPage::BrewTransitionProfile,
    NextionPage::BrewManual, NextionPage::Flush, NextionPage::Descale,
    NextionPage::SettingsBoiler, NextionPage::SettingsSystem, NextionPage::Unknown,
    NextionPage::BrewGraph, NextionPage::BrewMore, NextionPage::ShotSettings,
    NextionPage::GraphPreview, NextionPage::Unknown, NextionPage::Unknown, NextionPage::Led
  };
  return id < sizeof(pages) / sizeof(pages[0]) ? pages[id] : NextionPage::Unknown;
}

inline bool numberValid(uint32_t value, uint32_t limit = UINT16_MAX) {
  return value != UINT32_MAX && value <= limit;
}

template <size_t N>
bool formatWeight(char (&text)[N], float grams) {
  if (!std::isfinite(grams)) return false;
  const int count = std::snprintf(text, N, "%.1fg", static_cast<double>(grams));
  return count > 0 && static_cast<size_t>(count) < N;
}

// Decode only the messages used here. Every byte is consumed once, including
// partial page/touch events. A command callback must never run inside a get.
struct Frame {
  uint8_t bytes[PROFILE_NAME_LENGTH + 3]{};
  uint8_t used = 0;
  uint32_t started = 0;

  bool push(uint8_t byte, uint32_t now) {
    if (now - started >= 50) used = 0;
    if (used == 0) {
      if (byte != '#' && byte != 0x66 && byte != 0x70 && byte != 0x71 && byte != 0x88) return false;
      started = now;
    }
    bytes[used++] = byte;
    const uint8_t type = bytes[0];
    if (type == '#') {
      if (used == 2 && byte != 2) used = 0;
      if (used != 4) return false;
      used = 0;
      return bytes[2] == 'T' || bytes[2] == 'P';
    }
    const bool terminated = used >= 4 && bytes[used - 3] == 0xff && bytes[used - 2] == 0xff && byte == 0xff;
    if (type == 0x70) {
      if (!terminated && used < sizeof(bytes)) return false;
      if (terminated) bytes[used - 3] = 0;
    } else if (used < (type == 0x71 ? 8 : type == 0x66 ? 5 : 4)) {
      return false;
    }
    used = 0;
    return terminated;
  }

  uint32_t number() const {
    return bytes[1] | (uint32_t(bytes[2]) << 8) | (uint32_t(bytes[3]) << 16) | (uint32_t(bytes[4]) << 24);
  }
};

// The Nextion responds to "get h0.val" with 0x71, four little-endian bytes and FF FF FF.
// Allow one outstanding request. Invalidate missing or late samples before driving the pump.
class ManualFlow {
public:
  bool requestDue(uint32_t now) {
    if (pending || (valid && now - requestedAt < 50)) return false;
    requestedAt = now;
    pending = true;
    return true;
  }

  void accept(uint32_t value, uint32_t now) {
    valid = pending && now - requestedAt < 100 && numberValid(value, 150);
    pending = false;
    if (valid) {
      receivedAt = now;
      tenths = static_cast<int>(value);
    }
  }

  bool sample(int &value, uint32_t now) const {
    if (!valid || now - receivedAt >= 100) return false;
    value = tenths;
    return true;
  }

  bool waiting() const { return pending; }
  bool expired(uint32_t now) const { return pending && now - requestedAt >= 100; }

private:
  bool pending = false;
  bool valid = false;
  uint32_t requestedAt = 0;
  uint32_t receivedAt = 0;
  int tenths = 0;
};
}
