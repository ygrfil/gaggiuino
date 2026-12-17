# Purpose

- Own firmware hardware integration for sensors, actuators, communication, and safety peripherals.

# Ownership

- Pump, pressure, temperature, thermocouple, LED, TOF and watchdog drivers live here.
- Scale and ESP source files are excluded from the primary build by `platformio.ini`.

# Local Contracts

- Preserve primary build exclusion of runtime scales unless the no-scales fork contract changes.
- Hardware driver changes must keep actuator fail-safe behavior explicit for pump, heater, valve, and relays.
- Sensor readings should keep units and smoothing assumptions traceable to downstream controllers.
- Keep the Gen 2 conversion in `pressure_calibration.h`. Convert every signed 12-bit count, including 109, without range rejection. Use the zero-pressure pump curve for negative values. Keep operating pressure cutoffs independent.
- Use the STM32 master pin overload of `Wire.begin` at 100 kHz. Check connectivity at `ads.begin()` and prime AIN0 with one discarded continuous-mode `readADC(0)` on initial setup and restart. Use checked register transfers for subsequent connectivity checks.
- Verify bus state, register transfers, configuration, conversion status and word alignment. Ignore unused comparator settings. Keep raw count reporting in `PRESSURE_DIAGNOSTIC` builds.
- Allow one complete retry on an idle bus after a transport error in operation. Permit subsequent checked reads after transport failures regardless of sample age. Report recovered errors and leave pressure unchanged on failure. Reinitialize after 500 ms with outputs off.
- Only `STARTUP_LOGGER` records ADS1015 register words from the existing transfers. Clear both validity flags for each attempt and after any idle check. Distinguish missing data from zero without adding I²C transactions.
- Keep I²C waits bounded in the STM32 driver and retry initialization only with outputs off. An enabled tank sensor must supply fresh data.
- Update PID state once per thermocouple sample, and drive the heater window on every loop. Read and reset pump pulses atomically. Invalid flow estimates must turn the pump off.
- In the operating image, read one MAX31855 frame at 1 MHz in SPI mode 0. Decode signed quarter degrees and D2:0 fault bits from that same frame. Keep the existing temperature acceptance and shutdown behavior.
- `temperature_diagnostics.h` retains 41 samples ending at the first temperature fault in RAM. Include switch states, setpoints, offset, heater pin and pump demand before shutdown. Send only after shutdown in bounded USB CDC writes and replay on DTR reconnect. Leave the isolated startup logger protocol unchanged.
- Use the higher of raw and filtered pressure for brew pressure control and the handoff from restricted flow. Keep calibrated pulse volume based on filtered pressure.
- Apply `MAX_BREW_PRESSURE_BAR` to manual and automatic flow when no lower profile restriction applies. Keep the pump model and sensor fault stops independent.

# Work Guidance

- Avoid blocking I/O in hot loop paths.
- Keep initialization order compatible with `src/gaggiuino.ino`.

# Verification

- Run `pio run -e all-pcb-stlink` after peripheral integration changes.
- Run `pio test -e test` when behavior is covered by native logic tests.

# Child DOX Index

- No child DOX files.
