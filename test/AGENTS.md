# Purpose

- Own native Unity tests and the desktop Gen 2 comparison.

# Ownership

- `test_main.cpp` registers all test suites.
- `gen2_comparison.py` runs the upstream pressure and boiler-fill routines with synthetic inputs on the host. Pin the Blackpill reference commit and build in a temporary directory.
- `loop_replay.py` compiles the operating sketch against simulated peripherals and can run Clang analysis on those same sources.
- `tests/` owns individual test suites.
- `utils/` owns test helpers.

# Local Contracts

- Add new test suites to `test_main.cpp` so PlatformIO runs them.
- Keep tests deterministic and hardware-independent.
- Keep standard-library bounds assertions enabled for native tests on both libc++ and libstdc++.
- Prefer testing shared logic in `lib/Common` or isolated firmware modules rather than depending on live MCU peripherals.

# Work Guidance

- Name test entry functions consistently as `runAll...Tests()`.
- Keep regression tests close to the behavior changed.

# Verification

- Run `pio test -e test` after modifying tests or tested logic.
- After the operating build, run `python3 -B test/loop_replay.py` and repeat with `--analyze`.
- With the complete Git history and all-pcb-stlink libraries installed, run `python3 -B test/gen2_comparison.py` to check ADC conversion and fill decisions against Gen 2.

# Child DOX Index

- `tests/AGENTS.md` - individual Unity test suites.
- `utils/AGENTS.md` - test helper utilities and desktop comparison fixtures.
