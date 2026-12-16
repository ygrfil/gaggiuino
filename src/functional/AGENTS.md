# Purpose

- Own high-level machine workflows such as brewing, descale, and predictive water/shot logic.

# Ownership

- Coffee workflow lives in `just_do_coffee.*`.
- `machine_control.h` owns switch deadlines, startup fill and idle pressure release.
- `descale.*` owns timed descale and backflush steps.
- Predictive no-scales estimation contracts live in `predictive_weight.h`.

# Local Contracts

- Count calibrated pulse volume once per sample. Keep smoothed flow out of accumulated shot weight. Manual flow bypasses profile-specific preinfusion and pressure-phase gates.
- A cold fill requires raw pressure response and filtered settling. Interruption or a five-second timeout blocks further operation until restart.
- Use elapsed time for maintenance. Disable heat, keep the group valve closed during descale, and bound backflush priming separately from the cycle timer.
- Workflow changes that affect heater, pump, valve, steam, or standby behavior must account for fail-safe states.
- Keep workflow logic compatible with LCD commands and system state transitions.
- Steam refill must not treat brew-circuit pressure as direct boiler pressure; pressure can remain trapped upstream of the boiler check valve.

# Work Guidance

- Favor explicit state transitions over hidden side effects.
- Keep timing and thresholds easy to trace from sensor inputs to actuator outputs.

# Verification

- Run `pio test -e test` for testable workflow math/state changes.
- Run `pio run -e all-pcb-stlink` for firmware integration changes.

# Child DOX Index

- No child DOX files.
