# Purpose

- Own common C++ modules shared across firmware, tests, and ESP/STM communication boundaries.

# Ownership

- Controllers: PID and pressure control.
- Data/protocol models: MCU comms, measurements, sensors state, system state, profiling phases.
- Utilities: inactivity tracking and general helpers.

# Local Contracts

- Keep serialized message formats compatible across STM firmware, ESP webserver firmware, and web UI consumers.
- Validate the serialized phase count against the payload length before resizing or copying a profile.
- An empty or completed profile has no active phase (index `-1`). Reset the profiler before starting a new shot. Time and pumped-water limits apply even before predicted output begins.
- Controller changes must preserve deterministic behavior and be covered by native tests.
- At or above the pressure target, command zero pump duty immediately and clear the integral. Resume pressure control from zero under the slew limit.
- Use `SensorState::controlPressure()` for pressure exits. Either reading reaching the upper threshold ends the phase. Both must fall below a lower threshold to trigger that exit.
- Avoid introducing Arduino-only dependencies into modules that are exercised by native tests.

# Work Guidance

- Keep calculations explicit about units, ranges, and saturation behavior.
- Prefer plain structs and stable field names for communication payloads.

# Verification

- Run `pio test -e test` after changes to controllers, profiling, serializer, measurements, or state structures.

# Child DOX Index

- No child DOX files.
