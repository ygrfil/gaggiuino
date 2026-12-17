#pragma once

#include <stdint.h>

class ADS1015 {
public:
  explicit ADS1015(uint8_t) {}

  bool connected = true;
  uint16_t config = 0x8583;
  uint16_t conversion = 166 << 4;
  bool acceptConfig = true;
  bool conversionComplete = true;
  int8_t error = 0;
  unsigned connectionChecks = 0;
  unsigned primingReads = 0;
  unsigned singleRequests = 0;
  unsigned continuousRequests = 0;
  bool isConnected() { ++connectionChecks; return connected; }
  bool begin() { return isConnected(); }
  int8_t getError() {
    const int8_t result = error;
    error = 0;
    return result;
  }
  void setGain(uint8_t gain) { gainBits = gain; }
  void setDataRate(uint8_t rate) { rateBits = rate; }
  void setMode(uint8_t mode) { modeBit = mode; }
  void requestADC(uint8_t channel) {
    if (!connected || !acceptConfig) return;
    if (modeBit) ++singleRequests;
    else ++continuousRequests;
    config = ((4 + channel) << 12) | (gainBits << 9) | (modeBit << 8) | (rateBits << 5) | 0xb;
    if (modeBit && conversionComplete) config |= 0x8000;
  }
  int16_t readADC(uint8_t channel) {
    ++primingReads;
    requestADC(channel);
    return static_cast<int16_t>(conversion) >> 4;
  }

private:
  uint8_t gainBits = 0, rateBits = 4, modeBit = 1;
};

class ADS1115
{
public:
  ADS1115(int);
  void begin();
  void setGain(int);
  float getValue();
  int getError();
  void readADC(int);
  void setMode(int);
  void setDataRate(int);
  bool isReady(void);
  bool isConnected(void);
};
