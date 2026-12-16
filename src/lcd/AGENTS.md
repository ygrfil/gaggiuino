# Purpose

- Own firmware-side LCD communication and display state handling.

# Ownership

- `lcd.h` defines LCD-facing contracts.
- `nextion.cpp` implements Nextion/TJC communication and page/value synchronization.
- `lcd_protocol.h` decodes bounded frames, tracks manual flow freshness and formats weight.

# Local Contracts

- Keep LCD page IDs, command names, and upload payloads aligned with `lcd-hmi/` source assets and tracked TFT files.
- User activity detection must remain compatible with inactivity standby behavior.
- Avoid display updates that block the firmware loop unnecessarily.
- Wait for a `sendme` response at boot and after display reset. Map the HMI page directory order through `lcd::protocolPage`, which differs from the custom `#P` codes. Keep outputs off until configuration and mode have been synchronized.
- Fetch settings only at rest with outputs off. Validate complete candidate settings before applying or saving, and discard incomplete replies without invoking nested triggers.
- Poll the manual slider asynchronously. Stop the pump without a valid sample younger than 100 ms and reset the cached reading when the operation ends.

# Work Guidance

- Keep UI protocol changes small and mirrored in display assets or web/ESP consumers when relevant.

# Verification

- Run `pio run -e all-pcb-stlink` after LCD firmware changes.
- Run `pio test -e test` for frame decoding, freshness and formatting.
- No automated HMI round-trip verification exists yet.

# Child DOX Index

- No child DOX files.
