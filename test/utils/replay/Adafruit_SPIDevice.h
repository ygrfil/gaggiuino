#pragma once
#include "Arduino.h"
struct SPIClass { SPIClass(int, int, int) {} };
constexpr int SPI_BITORDER_MSBFIRST = 1, SPI_MODE0 = 0;
struct Adafruit_SPIDevice {
  Adafruit_SPIDevice(int, int hz, int bits, int mode, SPIClass*) {
    assert(hz == 1000000 && bits == SPI_BITORDER_MSBFIRST && mode == SPI_MODE0);
  }
  bool begin() { return true; }
  bool read(uint8_t* buf, size_t len) {
    assert(len == 4);
    constexpr uint32_t frame = (22u * 4) << 18;
    for (int i = 0; i < 4; ++i) buf[i] = frame >> (24 - 8 * i);
    return true;
  }
};
