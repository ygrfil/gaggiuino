#pragma once
struct FakeWire {
  int reg = 0, index = 0;
  bool shortRead = false;
  void begin() {}
  void end() {}
  void setClock(int) {}
  void beginTransmission(int) {}
  int write(int r) { reg = r; return 1; }
  int endTransmission() { return 0; }
  int requestFrom(int, int) { index = 0; return shortRead ? 1 : 2; }
  int read();
};
inline FakeWire Wire;
