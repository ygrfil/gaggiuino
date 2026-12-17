#pragma once
#include "Arduino.h"

// Immediate Nextion replies. All time progression belongs to the test.
struct EasyNex {
  std::deque<int> input;
  std::map<String, uint32_t> vals;
  std::map<String, String> txt;
  std::deque<String> colors;
  int page = 1;
  explicit EasyNex(int) {}
  void begin(int) {}
  void writeNum(const String& key, uint32_t n) { vals[key] = n; }
  void writeStr(const String& key, const String& value) { txt[key] = value; }
  void writeStr(const String& command) {
    if (command.substr(0, 3) == "qPf") colors.push_back(command);
    if (command == "sendme") {
      input.insert(input.end(), {0x66, page, 255, 255, 255});
      return;
    }
    if (command.substr(0, 4) != "get ") return;
    const auto key = command.substr(4);
    input.push_back(0x71);
    for (unsigned shift = 0; shift < 32; shift += 8)
      input.push_back((vals[key] >> shift) & 255);
    input.insert(input.end(), {255, 255, 255});
  }
  int readByte() {
    if (input.empty()) return -1;
    const int value = input.front();
    input.pop_front();
    return value;
  }
};
