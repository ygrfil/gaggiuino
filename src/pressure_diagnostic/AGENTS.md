# Purpose

- Compare pressure readers or capture Blackpill startup signals on an isolated low-voltage service bench.

# Ownership

- `main.cpp` owns the pressure comparison entrypoint, ADC setup, paired sampling and result display. `comparison.h` owns the fixed-size summaries.
- `startup_logger.cpp` owns startup acquisition and USB delivery. `startup_trace.h` owns bounded RAM storage, classification, formatting and repeatable transmission.

# Local Contracts

- Keep all actuator pins low. Never link the operating sketch, pump driver, heaters, settings storage or switch handlers.
- For comparison, read the same running ADC with both readers, alternate read order and retain the final results in RAM. Use the operating calibration only to classify raw counts.
- After pass 2 pairs, observe the checked reader alone for 1,000 attempts at the pressure sampling interval. Keep this summary separate from paired means. Count direct in-range to low transitions and the longest in-range run in samples. Exclude read failures from count statistics and break the run on any failure or out-of-range reading.
- Only send display probes and diagnostic messages. The logger may record switch bits and numeric screen events. Never dispatch them to machine handlers or store display text.
- Record the checked initial ADC attempt, 10 seconds of checked reads and retries, then 10 seconds of continuous observation including range faults. Timestamp events and samples from setup. Report dropped records and missing data explicitly.
- Freeze the capture before USB transmission. Repeat the same `GAGGIUINO_BENCH_V1` report while connected. Preserve partial writes, include a payload line count and CRC-32, and begin a fresh frame on reconnect. Keep data only until power loss or reset.

# Work Guidance

- Keep each diagnostic opt-in with its own source filter. Require physical isolation from mains and all machine loads for service. Firmware cannot ensure pin states during reset or programming.

# Verification

- Build with `pio run -e pressure-diagnostic` and `pio run -e startup-logger`. Inspect the linked ELFs for machine-control symbols. Run `pio test -e test` for summaries and trace replay.
- For protocol changes also run `python3 -B -m unittest discover -s scripts -p 'test_capture_startup.py'`.

# Child DOX Index

- No child DOX files.
