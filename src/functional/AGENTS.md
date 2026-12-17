# Purpose

- Own high-level machine workflows such as brewing, descale, and predictive water/shot logic.

# Ownership

- Coffee workflow lives in `just_do_coffee.*`.
- `machine_control.h` owns switch deadlines, pressure sensor recovery, startup fill, residual pressure at preinfusion start and idle pressure release.
- `descale.*` owns timed descale and backflush steps.
- Predictive no-scales estimation contracts live in `predictive_weight.h`.

# Local Contracts

- Collect pump pulses at pressure samples using filtered pressure and at each flow boundary. Divide the summed volume by elapsed time for the 50 ms flow update. Keep smoothed flow out of shot totals.
- Tare settles volume without restarting the 50 ms flow timer. Include any clicks drained by tare in the original rate window at the next normal sample pressure.
- Count pending extraction pulses once before ending a shot or taring. Preserve total pumped water through tare and exclude maintenance cycles. Manual flow bypasses profile-specific preinfusion and pressure-phase gates.
- For pressure-triggered preinfusion, wait for an initially high reading to fall before accepting a new rise. Keep the original deadline. Track pressure peaks between flow samples and compare flow changes across pulse-bearing samples.
- Exclude lockout and standby from idle pressure-release timing. Preserve a failed release until pressure drops.
- Skip startup fill above 85 °C. Otherwise start at 35% on the first eligible Home loop with switches off at or after 3 s. Measure from the first pump command even when Home is late. After 1 s accept filtered changes strictly between −0.001 and +0.02 bar. Complete at 5 s even without a rise. Stop outputs on completion.
- Allow one pause for an ADC configuration or format fault during cold fill. Require 250 ms of fresh samples with outputs off before resuming. Keep the original deadline. Cancellation or an unresolved fault still blocks operation.
- During startup, reaching `MAX_BREW_PRESSURE_BAR` on either pressure reading blocks startup and interrupts any active fill.
- Outside a paused fill, require three seconds of fresh readings after ADC reinitialization or startup pressure limit. Time recovery from the first completed valid sample. Keep outputs off and reset the interval on a fault, stale sample or switch activation.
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
