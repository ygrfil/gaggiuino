# Purpose

- Own mock implementations of Arduino and hardware libraries for native tests.

# Ownership

- Mock headers and sources stand in for hardware dependencies such as ADS1X15, HX711, NCP5623, PSM, EasyNextionLibrary, Wire, and watchdog APIs.

# Local Contracts

- Keep mock public APIs compatible with the production libraries referenced by firmware code.
- Do not add behavior that makes native tests pass while contradicting realistic call order or value semantics.
- The ADS1015 mock tracks connection checks, read-and-clear errors, priming reads, mode requests and single-shot completion. Pressure tests simulate checked transfers of left-aligned conversion words and configuration through Wire.
- The PSM mock records commanded power. Keep heater and valve pins distinct for output assertions.
- Simulate interrupted backup and primary writes independently. Preserve physical contents through a simulated cache reset.
- The STM32 flash mock separates the EEPROM buffer from flash. Model failed writes in the buffer and count physical write attempts and reloads.

# Work Guidance

- Model only what tests need, with explicit defaults and reset behavior.

# Verification

- Run `pio test -e test` after mock changes.

# Child DOX Index

- No child DOX files.
