# Purpose

- Own helper utilities for native tests and desktop comparisons.

# Ownership

- Test helper headers and implementation files live here.
- `gen2_comparison.cpp.in` simulates the Gen 2 ADC and fill inputs. Compare first pump time and completion separately. Late Home intentionally starts a cold fill where Gen 2 skipped it. Keep its output commands inert and its build separate from board firmware.

# Local Contracts

- Keep helpers deterministic and free of hidden global state unless tests reset it explicitly.
- Avoid making helpers depend on production hardware libraries.

# Work Guidance

- Prefer small helper functions that make tests easier to read without hiding the behavior under test.

# Verification

- Run `pio test -e test` after helper changes.
- Run `python3 -B test/gen2_comparison.py` for the desktop fixture.

# Child DOX Index

- `replay/AGENTS.md` owns the desktop operating-loop fixture and its dedicated device mocks.
