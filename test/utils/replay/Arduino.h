#pragma once

#include <array>
#include <cassert>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <map>
#include <string>

using String = std::string;
inline String operator+(const String& s, int i) { return s + std::to_string(i); }

constexpr int HIGH = 1, LOW = 0, OUTPUT = 1, INPUT_PULLUP = 2, FALLING = 3;
constexpr int PA0 = 0, PA1 = 1, PA5 = 5, PA6 = 6, PA7 = 7, PA15 = 15;
constexpr int PB4 = 20, PB15 = 31, PC13 = 45, PC14 = 46, PC15 = 47;
constexpr int PIN_WIRE_SDA = 32, PIN_WIRE_SCL = 33, TIM9 = 9, Serial2 = 2;
inline int pins[64]{};
inline void digitalWrite(int pin, int value) { pins[pin] = value; }
inline void pinMode(int pin, int mode) { if (mode == INPUT_PULLUP) pins[pin] = HIGH; }
inline int digitalRead(int pin) { return pins[pin]; }

inline uint32_t nowMs = 2000;
inline uint32_t millis() { return nowMs; }
inline void delay(unsigned ms) { nowMs += ms; }
struct MockSerial {
  bool dtr() { return false; }
  int availableForWrite() { return 0; }
  size_t write(const uint8_t*, size_t) { return 0; }
};
inline MockSerial Serial;
