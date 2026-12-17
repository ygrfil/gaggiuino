#pragma once

#include <array>
#include <cassert>
#include <cstdint>
#include <cstring>

// Model the buffered, commit-on-put API used on Blackpill. A failed put
// still updates the library cache, so only a new flash read detects it.
constexpr size_t E2END = 16383;

struct MockFlashStorage {
  std::array<uint8_t, E2END + 1> flash{}, buffer{};
  bool initialized = false, failWrite = false;
  unsigned fills = 0, writes = 0;

  void fill() {
    buffer = flash;
    ++fills;
  }

  void init() {
    if (!initialized) fill();
    initialized = true;
  }

  template<class T>
  T &get(int index, T &value) {
    init();
    assert(index >= 0 && size_t(index) + sizeof(T) <= buffer.size());
    std::memcpy(&value, buffer.data() + index, sizeof(T));
    return value;
  }

  template<class T>
  const T &put(int index, const T &value) {
    init();
    assert(index >= 0 && size_t(index) + sizeof(T) <= buffer.size());
    std::memcpy(buffer.data() + index, &value, sizeof(T));
    ++writes;
    if (!failWrite) flash = buffer;
    return value;
  }
};

inline MockFlashStorage mockFlashStorage;
inline void eeprom_buffer_fill() { mockFlashStorage.fill(); }
