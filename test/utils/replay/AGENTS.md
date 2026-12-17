# Purpose

- Exercise the operating loop on the desktop with synthetic inputs.

# Ownership

- `loop.cpp.in` drives the real sketch. Local headers model the clock, serial display, switches, thermocouple and pump. Reuse shared flash and ADS mocks.

# Local Contracts

- Keep all outputs inert. Use a fresh process for each scenario and slot. The desktop compiler needs explicit sketch declarations in `prototypes.h`.

# Work Guidance

- Pass only the saved flash record between profile selection and restart processes. Check save failure, retry, repeated taps, temporary defaults, restored display selection and first brew phase for all five slots.
- Delay Home beyond the former boot deadline for each profile. Check cold pump duty, valve opening, heater inhibition and shutdown at completion.
- Compare tare and uninterrupted shots at identical timestamps, including a pressure change between samples.

# Verification

- Run `python3 -B test/loop_replay.py` and repeat with `--analyze` after building the operating target.

# Child DOX Index

- No child DOX files.
