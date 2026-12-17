<div align="center">
<b>BLACKPILL PCB FORK - MODERNIZED FOR A NO-SCALES MACHINE</b>

[![Gaggiuino](/images/GAGGIUINO_LOGO_transp.png)](https://gaggiuino.github.io/#/)
  
[![Compile Sketch](https://github.com/Zer0-bit/gaggiuino/actions/workflows/compile-sketch.yml/badge.svg)](https://github.com/Zer0-bit/gaggiuino/actions/workflows/compile-sketch.yml)
[![Discord Chat](https://img.shields.io/discord/890339612441063494)](https://discord.gg/eJTDJA3xfh "Join Discord Help Chat")
</div>

## Fork Summary

The owner-confirmed rollback image is [Blackpill Gen 2 pressure c59cb2d7](Blackpill-Gen2-pressure-c59cb2d7.bin), tagged `firmware-c59cb2d7`. The current `all-pcb-stlink` build adds temperature diagnostics, profile and settings corrections, and pressure-aware pulse estimates. The G2 label identifies the source inputs. Use `shasum -a 256` for the exact binary.

The original touchscreen remains compatible. Mode changes capture outgoing edits, the System page rounds pump calibration to four decimal places, and fault and save messages wait for an available popup. Taring during a shot keeps the controller's flow sampling on its normal schedule.

On the 512 KiB Blackpill F411CE, the operating build reserves the upper 256 KiB for settings. Unchanged page and profile saves skip flash programming. Before replacing a valid primary record in sector 7, the firmware verifies a backup of that record in sector 6. If the primary is damaged, startup can recover the preceding settings. Recovered v14 settings are written back on the next explicit save. The backup is created on a changed save, not at boot. A full-chip erase removes both records.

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
- Tap a profile once to remember it after power-off. A repeated tap skips the write. Loading factory defaults is temporary. If the screen says “Choice not saved”, tap the profile again to retry.
- Page saves take effect immediately after flash verification. Only the displayed page is saved. Changing preinfusion mode refreshes the shared soak time and the visible mode determines which duration is saved.
- Updated the Blackpill dependency baseline in PlatformIO.

## Default Profiles
The shipped profile order is:

1. `Rao Best Practice`
2. `Classic 9 Bar`
3. `Light Roast Flow`
4. `Blooming Espresso`
5. `Dark Roast Comfort`

All five defaults use the brew switch to stop the shot. Profile phases still run automatically. Rao holds its eight-second soak. Blooming ends its soak after 30 seconds or when raw and filtered pressure are both below 0.6 bar. It no longer uses estimated weight to end the soak.

The owner's manual-stop slots with the old exit pairs (Rao 600 mL and 4 bar, Blooming 650 mL and 5 g) load with those pairs disabled. The corrections take effect in memory without a v14 boot write. The next explicit settings or profile save persists them. Other settings, including dose, brew temperature and calibration, stay as saved. A factory reset is unnecessary.

Pulse volume uses the filtered pressure at each collection, normally every 10 ms. The controller still updates flow every 50 ms. Ending a shot or taring accounts for the partial interval once. Estimated weight starts at detected output or graph tare. It cannot measure passive drips. Manual flow uses its own output detection.

## Temperature fault trace

The operating firmware distinguishes `TEMP HIGH`, `TEMP LOW`, `TEMP INVALID`, `TC OPEN`, `TC SHORT GND`, `TC SHORT VCC` and `TC MULTIPLE`. The controller reads the temperature and fault bits in one MAX31855 transfer. Steam control and the 170 °C raw cutoff are unchanged. A pending temperature warning takes priority over ordinary status messages.

The first temperature fault per boot freezes up to 40 preceding samples (about four seconds) plus the failing sample in RAM. Reset or power loss clears the trace. In an electrically isolated service setup, a 115200 baud USB CDC terminal with DTR asserted receives the trace after shutdown. Close and reopen the terminal to replay. Do not connect a computer directly to an energized machine or keep a malfunctioning machine powered to retrieve a trace.

Save the lines from `TEMP_TRACE BEGIN` through `TEMP_TRACE END`. The CSV contains uptime in ms, the raw hexadecimal word, signed quarter degrees, offset, steam and brew setpoints, switches (brew 1, steam 2, hot water 4), heater pin and commanded pump percent. Divide the quarter-degree count by four for raw °C only when bits 0–2 are clear. The output columns show commanded states going into the sample. The separate startup logger uses a different protocol.

## Operating limits

- Start with switches off and Home selected. Above 85 °C startup skips filling. Otherwise the pump starts at 35% once the display and sensors are ready and at least three seconds have elapsed since startup. A slow touchscreen cannot use up the fill window. After more than one second from the first pump command, a filtered pressure change strictly between −0.001 and +0.02 bar completes startup. The fill ends five seconds after the first command even if pressure has not settled. A flat signal can satisfy this check. Completion does not confirm water level.
- An ADC configuration or format fault can pause filling once. Recovery requires 250 ms of fresh readings with switches off on Home and keeps the original five-second fill deadline. Cancellation or an unresolved interruption can still display `CHECK BOILER FILL` and require a restart.
- During startup, either raw or filtered pressure at 10 bar blocks operation. After a high reading, both must remain below 10 bar for three seconds with all switches off before startup can proceed. Reaching the limit during filling interrupts the fill.
- The pump pauses when either raw or filtered pressure reaches the phase limit. Light Roast Flow uses 2.5 bar during preinfusion and 9 bar during extraction. Manual flow and phases without a lower pressure limit use a 10-bar ceiling.
- Rao and Blooming Espresso enter soak when pressure reaches the preinfusion target. If pressure is already that high at the start, the pump waits for it to fall first. `PRESSURE NOT DOWN` stops the shot if it stays high through the preinfusion deadline.
- The raw temperature cutoff is 170 °C. Either raw or filtered pressure at 11 bar stops operation. A shot also stops if pressure exceeds the calibrated pump model's usable range. High pressure can keep the machine inhibited after a switch is released.
- The normal Blackpill firmware initializes the pressure sensor on the board's I²C pins at 100 kHz. It starts continuous conversion on AIN0, discards the first read and waits 10 ms before using a checked sample. This applies to every profile and requires no diagnostic flash.
- `PRESS I2C BUS/WRITE/READ` identifies the failed communication step. `PRESS ADC INIT/CONFIG/DATA` identifies an initialization, configuration or sample format failure on the ADS1015. Each sample checks channel, gain, conversion status, mode and rate. Unused comparator settings do not block operation.
- Every complete, correctly formatted signed ADS1015 reading enters the [Blackpill conversion](src/peripherals/pressure_calibration.h) and Kalman filter. A count of 109 converts to −0.513 bar. Negative readings use the zero-pressure end of the pump curve. The bench diagnostics still label low and high counts.
- A transient I²C error gets one immediate retry if the bus is idle. The display reports the error even if the retry succeeds. After initialization, repeated communication failures leave the last measured pressure in use while normal 10 ms sampling continues. **Outputs can remain active beyond 250 ms. Pressure limits cannot detect a rise during the outage.** Initialization, configuration and format failures still stop outputs. With switches off the firmware reinitializes the bus after 500 ms. Outside a paused fill, `PRESSURE CHECK` requires three seconds of fresh readings.
- Automatic and manual extraction and hot water have independent two-minute limits. Steam has a 15-minute limit from switch activation. After an automatic stop or fault, all switches must stay off for 50 ms before restarting. For two-switch hot water, select steam first, then brew. Release both to finish.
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
python3 -B test/gen2_comparison.py
python3 -B test/loop_replay.py
python3 -B test/loop_replay.py --analyze
```

## USB startup logger

**For qualified service on an isolated low-voltage bench only.** Keep the machine unplugged. Before programming or connecting USB, physically isolate the Blackpill F411CE from mains and disconnect every machine load, including the pump, boiler heater and valve. Firmware cannot control pin states during reset or programming. Preserve settings before flashing. See [Gaggia safety guidance](https://www.gaggia.com/app/uploads/2023/09/4219-465-07801-MANUAL-GAG.-CLASSIC-2019-RI9380-USA-EN-FR-ES-Rev-00_Classic_Color_Vibes.pdf#page=10).

Build the [logger](src/pressure_diagnostic/startup_logger.cpp) with `pio run -e startup-logger`. Its only image is `.pio/build/startup-logger/firmware.bin`. The usual `all-pcb-stlink` command below selects operating firmware and must not be used for diagnostics.

The logger drives control pins low at setup and has no brewing, fill, settings storage or heater code. It observes screen messages and switch inputs without acting on them. After a short startup delay it records the first checked pressure sample, 10 seconds of checked reads with retries, then 10 seconds of observation including transient out-of-range values. A responsive display may briefly show `BENCH LOG - NO BREW` and later `USB LOG READY`. Collection works with the display absent. Startup timing is approximate. This test cannot check boiler water level or behavior under pump load.

Keep the isolated board powered without resetting it. The report stays in RAM and repeats over USB serial. A reset or power loss discards it. From the project root on the Mac, run

```bash
python3 scripts/capture_startup.py
```

The collector waits up to 90 seconds and saves one report under `.pio/diagnostics/startup-*.log` after verifying the payload line count and CRC-32. Close other serial monitors. If multiple USB modems are present, use `--port` with the controller's actual device path. The collector sends no commands and stores the file locally.

Read `TOTAL` for the recorded sample and event counts followed by their two drop counts. `SIGNAL` gives low, high, failed, in-range-to-low transitions and longest in-range run in samples. Merge `A` and `E` records by their first numeric field, microseconds since setup. ADC rows include duration in microseconds, method, result, raw conversion and configuration words in hex, and signed counts. A dash means unavailable. Event rows include screen boot markers, page replies, missing replies, switch changes, temperature in quarter degrees Celsius and transport diagnostics. The first screen boot marker can be normal. Later ones deserve comparison with the ADC timeline.

## Pressure reader comparison

The optional [bench diagnostic](src/pressure_diagnostic/main.cpp) is for a technician working with an isolated Blackpill and sensor, with the mains and all machine loads disconnected. Keep a machine that has released pressure abnormally unplugged pending inspection. This test cannot establish hydraulic pressure or verify operation under pump load.

```bash
pio run -e pressure-diagnostic
```

The diagnostic image is `.pio/build/pressure-diagnostic/firmware.bin`. It drives the pump, boiler and valve control pins low at setup, ignores machine switches and touch commands, and omits the operating sketch and settings storage. It never transitions to brewing. Flashing or erasing an image can still affect stored settings.

Each pass takes 200 pairs of adjacent readings on the same converter, alternating which reader goes first. Passes 1 and 3 use the original calls from `5fb28ba` without its bus-reset routine. With the installed STM32 framework, the original integer pin arguments select the address overload of `Wire.begin` before the ADS library starts master mode. Pass 2 uses the operating firmware's explicit pin overload and validated startup sample. Both paths discard the first conversion.

After the pairs in pass 2, `ADC WATCH` takes 1,000 additional readings with the checked reader alone, at least 10 ms apart. This leaves the converter running continuously so drops remain visible. It does not simulate retries, switches or boiler fill. After about 18 seconds total, the LCD cycles through the watch results and paired comparisons. The USB serial report at 115200 baud also includes setup status, means and the largest paired difference. Results remain in RAM until reset.

| Example LCD message | Meaning |
|---|---|
| `MIN 100 MAX 166` | Lowest and highest watch counts. Failed reads are excluded. `NO ADC DATA` means all reads failed. |
| `LOW 250/1000` | 250 of 1,000 attempts returned a count below 111. |
| `DROPS 4 RUN 150` | Four transitions directly from in range to low. The longest sequence of in-range counts contained 150 samples. RUN measures samples only and cannot certify recovery. |
| `HIGH 0 ERR 0` | Zero counts above 1554 and zero failed reads. Either condition breaks a run. |
| `1 OLD 166 NEW 102` | Pass 1 mean raw ADC counts for the library reader and the current checked reader. These are counts, not bar. |
| `2 LOW O0 N200` | On pass 2, zero legacy readings and 200 current readings were below 111 counts. |
| `3 ERR O0 N2 Z1` | Pass 3 had zero legacy read errors, two checked read errors and one ambiguous legacy zero. The library also returns zero for a short read. Incomplete passes do not show averages on the LCD. |

OLD and NEW compare reader implementations on the same board. Both recent operating builds use the checked reader. A consistent difference within passes points to the read path. If both columns move together only on pass 2, investigate initialization. If both stay low throughout, the two readers agree on a low signal. Compare against an independent pressure and electrical reference before making any calibration change. A brief difference can also reflect the time between readings.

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
- Valid v13 settings migrate to v14, retaining calibration. Unmodified v13 factory copies of Rao, Blooming and Dark Roast receive corrected defaults. The manual-stop corrections above also apply to matching older settings. Invalid or unsupported records reset to defaults. A flash erase also removes stored settings.
- Verify startup fill, switch release, the local display, steam performance and saved settings on the actual machine. Compare estimated stops with a weighed cup before changing calibration.
