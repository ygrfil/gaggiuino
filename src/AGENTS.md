# Purpose

- Own the primary STM32 Blackpill firmware for this no-scales Gaggiuino fork.

# Ownership

- `gaggiuino.ino` and root headers/source own boot, loop orchestration, pin setup, logging, and high-level machine flow.
- `settings_save.h` contains experimental page staging covered by native tests. Keep it outside the default firmware.
- `eeprom_data/` owns persisted settings, defaults, version metadata, and legacy migrations.
- `functional/` owns brew, steam, descale, and shot workflow logic.
- `lcd/` owns Nextion/TJC display communication.
- `peripherals/` owns hardware drivers and sensor/actuator integration.
- `pressure_diagnostic/` owns the opt-in pressure comparison and USB startup logger images. Exclude both from the operating firmware.

# Local Contracts

- This fork targets Blackpill PCB, `SINGLE_BOARD`, `MAX31855`, a 50 Hz baseline and local Serial2 display. Keep runtime scales and ESP communication excluded from the primary build.
- Do not re-enable scale runtime paths in the primary firmware without updating README, build filters, defaults, tests, and DOX.
- Keep `platformio.ini` build flags, source filters, and firmware assumptions in sync.
- EEPROM layout/version changes must preserve migration intent and update tests/defaults when behavior changes.
- Temperature fault handling must reject non-finite readings; keep the main sketch free of fast-math/Ofast assumptions so these checks remain effective.
- Gate operation on startup completion, validated settings and fresh temperature data. Shut down before blocking settings transactions or ADC recovery.
- Preserve the c59cb2d7 save triggers. Fetch the page into stored settings and call eepromWrite. Profile saves update the active profile after verification.
- Report I²C transfer errors once per interruption. After successful initialization continue normal 10 ms reads across transport errors regardless of sample age. Hold the last pressure and filter state. Reinitialize for initialization, configuration or format failures with switches off. Show `PRESSURE CHECK` during recovery and gate outputs until it completes.
- Allow one pause for an ADC configuration or format fault during automatic boiler fill. Stop all outputs and preserve the original fill deadline only while on Home with all switches off. Never resume a switched operation on sensor recovery.
- Apply the startup pressure check to the initial ADC reading and every subsequent sample until startup completes, including active boiler filling.
- Time steam and hot water independently from physical inputs. Stop immediately on interruption. Require 50 ms with all switches off after an automatic stop, interrupted operation or partial release of the hot-water combination.
- Preserve raw pressure and temperature cutoffs before dispatching any output mode, including maintenance. Keep profile and mode selection fixed during a shot.
- Build the preinfusion ramp from the first active extraction phase. Skip zero-duration transition slopes while preserving timed holds.

# Work Guidance

- Keep loop work non-blocking except where hardware startup explicitly requires sequencing.
- Prefer deterministic controller behavior and explicit safety fallbacks for heater, pump, valve, and relay logic.
- Follow existing C++ style: 2-space indentation, same-line braces, and concise embedded-friendly code.

# Verification

- Run `pio run -e all-pcb-stlink` for firmware build changes.
- Run `pio test -e test` for logic, controller, profile, EEPROM/default, or serialization changes.

# Child DOX Index

- `eeprom_data/AGENTS.md` - EEPROM schemas, defaults, metadata, and legacy versions.
- `functional/AGENTS.md` - brew/descale workflow and predictive shot logic.
- `lcd/AGENTS.md` - LCD communication and display state handling.
- `peripherals/AGENTS.md` - hardware drivers and sensor/actuator integration.
- `pressure_diagnostic/AGENTS.md` - isolated pressure reader comparison, startup tracing and USB replay.
