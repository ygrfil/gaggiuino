# Purpose

- Own helper scripts for PlatformIO source selection, version generation, SD/filesystem packaging and Mac USB bench log collection.

# Ownership

- `auto-version.py` hashes the target, firmware sources, build configuration and Python scripts for the displayed source ID. Normalize the project path in compiler macros. Use the finished binary SHA-256 for exact identification.
- `custom-src-dir.py` customizes PlatformIO source directory behavior.
- `make-sd.sh` builds or packages SD/filesystem artifacts.
- `capture_startup.py` receives bench reports. `test_capture_startup.py` exercises the protocol and serial connection with pseudo-terminals.

# Local Contracts

- Scripts invoked by `platformio.ini` are build-critical; preserve their command-line behavior and PlatformIO integration points.
- Avoid machine-specific absolute paths.
- Keep generated files out of version control unless the project already tracks them intentionally.
- Use standard-library Python for passive USB capture at 115200 baud. Never write commands or request a reset. Select a single `/dev/cu.usbmodem*` automatically or use explicit `--port`.
- Use one deadline for discovery and reconnects. Save only a complete `GAGGIUINO_BENCH_V1` frame up to 256 KiB with verified line count and CRC-32 over the LF-terminated payload. Keep both delimiters. Create a unique log under `.pio/diagnostics/` or an unused `--output` path.

# Work Guidance

- Prefer standard-library Python or POSIX shell features unless a dependency is already part of the build environment.
- Keep script output deterministic enough for CI/build logs.

# Verification

- Run `pio run -e all-pcb-stlink` after changing PlatformIO pre-scripts.
- For packaging script changes, run the script or document why hardware/tooling prevented verification.
- Run `python3 -B -m unittest discover -s scripts -p 'test_capture_startup.py'` to test capture without hardware.

# Child DOX Index

- No child DOX files.
