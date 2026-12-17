# Purpose

- Own persisted configuration structures, default profiles, EEPROM metadata, and legacy schema files.

# Ownership

- Current EEPROM contract lives in `eeprom_data.h`, `eeprom_data.cpp`, `eeprom_metadata.h`, and `default_profiles.h`.
- `settings_validation.h` owns the bounds and representation checks shared by LCD and storage.
- `legacy/` preserves older structures needed for migration/reset behavior.

# Local Contracts

- Any incompatible persisted settings change requires an intentional EEPROM version decision.
- v14 checks the header and settings with CRC-32. Validate before applying or saving, and verify flash before reporting success.
- Page and profile saves use `eepromSaveIfChanged` against actual flash. Migration and factory reset use `eepromWrite`.
- `settings_backup.h` preserves a verified copy of the preceding valid record in F411CE sector 6 before replacing sector 7. A failed backup leaves the primary untouched. Prefer valid primary data. Load a valid backup on primary failure and defer v14 repair until an explicit save. Keep the primary layout at 0x0807C000.
- For page saves, merge only the visible page fields into stored settings. Apply the live candidate after flash verification succeeds, preserving unrelated edits and measured mains frequency.
- v13 has the same payload and a metadata XOR. Migrate valid settings and calibration, updating only unchanged stock profiles. Reset invalid or unsupported records to defaults.
- Zero disables optional profile exits. All five defaults stop manually. Rao soaks for eight seconds. Blooming uses 30 seconds or pressure below 0.6 bar with no estimated-weight soak exit.
- On load, clear the matching manual Rao 600 mL / 4 bar and Blooming 650 mL / 5 g exit pairs in their named slots. Keep v14 read-only at boot. Persist the corrections with the next verified save and preserve other custom fields.
- Default profile changes must be validated against serializer/profile tests.
- Do not delete legacy schema files unless migration/reset behavior no longer references them.

# Work Guidance

- Keep defaults aligned with the no-scales Blackpill fork described in `README.md`.
- Use explicit units and conservative machine-safe defaults.

# Verification

- Run `pio test -e test` after default profile, metadata, or serialization-related changes.
- Run `pio run -e all-pcb-stlink` after structural EEPROM changes.

# Child DOX Index

- `legacy/AGENTS.md` - historical EEPROM schema definitions used for migration/reset compatibility.
