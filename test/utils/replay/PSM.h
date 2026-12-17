#pragma once
struct PSM {
  int duty = 0;
  long clicks = 0;
  PSM(int, int, int, int, int, int) {}
  void set(unsigned value) { assert(value <= 100); duty = value; }
  void stopAfter(long) {}
  long getCounter() { return clicks; }
  void resetCounter() { clicks = 0; }
  int cps() { return 100; }
  void initTimer(int, int) {}
  void setDivider(int) {}
  void shiftDividerCounter() {}
};
