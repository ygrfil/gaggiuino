# Purpose

- Own firmware hardware integration for sensors, actuators, communication, and safety peripherals.

# Ownership

- Pump, pressure, temperature, thermocouple, LED, TOF and watchdog drivers live here.
- Scale and ESP source files are excluded from the primary build by `platformio.ini`.

# Local Contracts

- Preserve primary build exclusion of runtime scales unless the no-scales fork contract changes.
- Hardware driver changes must keep actuator fail-safe behavior explicit for pump, heater, valve, and relays.
- Sensor readings should keep units and smoothing assumptions traceable to downstream controllers.
- Reject invalid ADS1015 samples before filtering. Keep I²C waits bounded in the STM32 driver and retry initialization only with outputs off. An enabled tank sensor must supply fresh data.
- Update PID state once per thermocouple sample, and drive the heater window on every loop. Read and reset pump pulses atomically. Invalid flow estimates must turn the pump off.

# Work Guidance

- Avoid blocking I/O in hot loop paths.
- Keep initialization order compatible with `src/gaggiuino.ino`.

# Verification

- Run `pio run -e all-pcb-stlink` after peripheral integration changes.
- Run `pio test -e test` when behavior is covered by native logic tests.

# Child DOX Index

- No child DOX files.
