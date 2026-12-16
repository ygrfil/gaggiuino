<div align="center">
<b>BLACKPILL PCB FORK - MODERNIZED FOR A NO-SCALES MACHINE</b>

[![Gaggiuino](/images/GAGGIUINO_LOGO_transp.png)](https://gaggiuino.github.io/#/)
  
[![Compile Sketch](https://github.com/Zer0-bit/gaggiuino/actions/workflows/compile-sketch.yml/badge.svg)](https://github.com/Zer0-bit/gaggiuino/actions/workflows/compile-sketch.yml)
[![Discord Chat](https://img.shields.io/discord/890339612441063494)](https://discord.gg/eJTDJA3xfh "Join Discord Help Chat")
</div>

## Fork Summary
This fork starts from the original `release/stm32-blackpill` Gaggiuino branch and is narrowed to one hardware target only:

- Blackpill PCB build
- `SINGLE_BOARD`
- `MAX31855` thermocouple interface
- 50 Hz baseline
- local Nextion display on Serial2, with no ESP link, scales or tank sensor enabled

It is intentionally a clean-break firmware fork for this machine, not a compatibility-preserving upstream patch set.

## What Changed
- Removed LEGO build targets and legacy non-Blackpill hardware paths.
- Removed scales from the runtime path and from the main firmware build.
- Updated the brew PID once per thermocouple sample. The heater output still switches between samples.
- Steam requires the physical switch. During heating the pump runs at 3% from 110 °C raw until the target is reached. The default 155 °C setting plus 7 °C offset targets 162 °C raw.
- Replaced the pressure-target pump heuristic with a PI-based pressure controller.
- Kept flow profiling support, but tuned it for a no-scales machine using pumped-water estimation.
- Added 25-minute inactivity heater standby:
  - heater off
  - pump off
  - steam relays off
  - MCU and display stay alive for wake/resume
- Updated default brew profiles with `Rao Best Practice` first.
- Validate display settings before use and verify settings writes against flash. EEPROM v14 protects the record with CRC-32.
- Updated the Blackpill dependency baseline in PlatformIO.

## Default Profiles
The shipped profile order is:

1. `Rao Best Practice`
2. `Classic 9 Bar`
3. `Light Roast Flow`
4. `Blooming Espresso`
5. `Dark Roast Comfort`

The stock Rao profile now holds the full eight-second soak. Optional pumped-volume exits are disabled in the stock profiles. For automatic shots the estimate counts each pump pulse once after output is detected. Smoothing affects the displayed rate and controller, while the accumulated amount uses the existing pump curve. Manual flow uses its own output detection, independent of the selected profile.

## Operating limits

- Start with all switches off and the display on Home. Above 85 °C displayed, startup skips filling. Otherwise the pump starts at 35% after the startup delay. It must see a pressure rise and settling within five seconds. A failed or interrupted fill holds the outputs off until restart. This pressure check cannot measure boiler water level.
- The raw temperature cutoff is 170 °C. Either raw or filtered pressure at 11 bar stops operation. A shot also stops if pressure exceeds the calibrated pump model's usable range. High pressure can keep the machine inhibited after a switch is released.
- Automatic and manual extraction and hot water have independent two-minute limits. Steam has a 15-minute limit from switch activation. After a stop or fault, turn all switches off before starting again. For two-switch hot water, select steam first, then brew. Release both to finish.
- Manual flow needs a fresh slider response within 100 ms. Settings are read only at rest with outputs off. The legacy heater power, divider and brew delta fields on the existing display do not tune the PID.
- The heater remains off on the backflush and descale pages. Releasing brew cancels either program. Backflush stops if priming fails to exceed 5 bar within ten seconds. Descale pulses through the wand with the group valve closed. The full sequence takes about 57 minutes. The default build cannot monitor the reservoir.

## Build
Primary firmware target:

```bash
pio run -e all-pcb-stlink
```

Native tests:

```bash
pio test -e test
```

## USB DFU Upload
With the Blackpill in DFU mode:

```bash
dfu-util -a 0 -s 0x08000000:leave -D .pio/build/all-pcb-stlink/firmware.bin
```

Or build and upload:

```bash
pio run -e all-pcb-stlink && dfu-util -a 0 -s 0x08000000:leave -D .pio/build/all-pcb-stlink/firmware.bin
```

## Notes
- Valid v13 settings migrate to v14, retaining calibration and customized profiles. Only unmodified factory copies of Rao, Blooming and Dark Roast receive corrected defaults. Invalid or unsupported records reset to defaults. A flash erase also removes stored settings.
- Verify startup fill, switch release, the local display, steam performance and saved settings on the actual machine. Compare estimated stops with a weighed cup before changing calibration.
