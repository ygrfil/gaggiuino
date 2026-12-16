#pragma once

#include <stdint.h>

class ADS1015 {
public:
  explicit ADS1015(uint8_t) {}

  bool connected = true;
  int16_t counts = 166;
  bool begin() { return connected; }
  void setGain(uint8_t) {}
  void setDataRate(uint8_t) {}
  void setMode(uint8_t mode) { continuous = mode == 0; }
  int16_t readADC(uint8_t channel) { return channel == 0 ? getValue() : 0; }
  int16_t getValue() { return connected && continuous ? counts : 0; }

private:
  bool continuous = false;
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
