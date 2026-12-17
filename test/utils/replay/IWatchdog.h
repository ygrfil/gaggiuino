#pragma once
struct FakeDog {
  void reload() {}
  bool isReset() { return false; }
  void clearReset() {}
  void begin(int) {}
};
inline FakeDog IWatchdog;
