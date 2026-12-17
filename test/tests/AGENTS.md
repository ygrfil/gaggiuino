# Purpose

- Own individual Unity test suites for shared firmware logic.

# Ownership

- Suites cover controllers, profiles and serialization, sensor failures, pressure comparison summaries, startup traces, switch and maintenance timers, pulse estimates, display frames and settings migration.

# Local Contracts

- New suites must expose a runner and be included from `test/test_main.cpp`.
- Tests should avoid hardware-only dependencies and use mocks/helpers where needed.
- Exercise all signed ADS1015 codes, transfer recovery after repeated failures beyond 250 ms, and the pump curve at 109 counts. Keep synthetic calibrations confined to tests.
- Check diagnostic summaries against constant and recurring lows, real zeros, failed reads, high counts and the 20-character LCD limit.
- Check startup trace counts and missing register data separately. Exercise capture limits, CRC-32 and complete replay after short writes or an interrupted connection.
- Check Gen 2 settling boundaries, flat pressure, late Home, timeout completion, cancellation and ADC recovery.
- Exercise page saves with unrelated live edits and both profile modes. Check flash write counts for identical settings, migration, corruption, failed writes and retries.

# Work Guidance

- Keep assertions specific to externally visible behavior or stable calculation contracts.

# Verification

- Run `pio test -e test` after changes.

# Child DOX Index

- No child DOX files.
