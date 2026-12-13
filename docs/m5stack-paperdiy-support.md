# M5Stack PaperDIY (K159)

The PaperDIY is an ESP32-S3-WROOM-1 N16R8 board (16 MB flash, 8 MB octal PSRAM)
with the same **ED047TC1 960×540 16-gray** parallel panel as the
[PaperS3](m5stack-papers3-support.md). M5Stack lists no touch, RTC, IMU, speaker or
microphone (the RTC is not yet confirmed on the schematic). Input is two side keys
plus a power button that only the M5PM1 power chip sees. The battery is 140 mAh and
M5Stack quotes about 41 mA typical draw, peaking at 161 mA.

Pin sources: M5GFX `board_M5PaperDIY` autodetect and M5Unified's board tables (see Sources below).
`libs/hardware/BoardPaperDIY/test/host/test_m5gfx_parity.py` compares them with
this profile at a pinned release, so a pin M5Stack corrects shows up as a test
failure.

## Sources

Every hardware fact, protocol convention and number the behavior depends on has to name where it
comes from. A fact with no source is written `UNSOURCED: <what would settle it>` in the code and is
listed as open in the table below. Accepted sources: a file and line in a pinned reference, a vendor
document with its page, the owner's spec or decision, or a measurement with its date and method.
`scripts/quality/check_sources.py` in the firmware repository checks this for the constant files.

Pinned references (the clones sit next to the firmware repositories and are checked out at these ids):

| Reference | Pinned at | Used for |
|---|---|---|
| M5GFX, github.com/m5stack/M5GFX | tag 0.3.1, `504242a08f9f0518455596316cd83e92c66aeb10` (2026-11-29) | panel pins, bus speed, panel size, PM1 power-on sequence (`src/board_detect/m5/generated/esp32s3_board_data.hpp:424-444, 1229-1244`, `src/board_detect/m5/pmic_ops.hpp:192-199`) |
| M5Unified, github.com/m5stack/M5Unified | tag 0.3.1, `fb20bf98cf73416bf15e004cd4b2237972900f7d` | PM1 register and bit names (`src/utility/power/M5PM1_Class.inl:16-50`), side keys (`src/M5Unified.inl:2009-2011`, `3135-3138`), charger pin (`src/utility/Power_Class.inl:4052-4057`), SD pins (`src/M5Unified.inl:229`) |
| M5PM1 library and datasheet, github.com/m5stack/M5PM1 | `315d2899c863ae34b59197392b9f4c59490751ef` (2026-10-29) | the button registers 0x48 to 0x4A, long-press delay, reset values: `docs/M5PM1_Datasheet_EN.pdf` (printed pages 23-24, 26) and `src/M5PM1.h:306-330` |
| M5PaperDIY-UserDemo, github.com/m5stack/M5PaperDIY-UserDemo | `71748ca831af4c67b18d63822fda45d1a2a1a739` (2026-10-29) | the vendor's own bring-up order and key use |
| M5Stack PaperDIY page, docs.m5stack.com/en/core/PaperDIY_Assembly_Kit | read 2026-12-13 (search result only) | specs, battery size, the schematic link. The schematic PDF itself has **not** been opened yet, so anything only it can settle (the LED wiring, the button wiring) is UNSOURCED |

### Facts and their sources

Status: **vendor** = a vendor file we can name; **owner** = the owner's decision;
**choice** = our engineering choice, not a hardware fact; **UNSOURCED** = open, settle it on the device
(first flash checklist in the firmware's `docs/paperdiy.md`) or on the schematic.

| Fact | Where used | Source | Status |
|---|---|---|---|
| PM1 address 0x6E | `M5Pm1.h` `ADDR` | M5Unified `src/utility/power/M5PM1_Class.hpp:15` | vendor |
| PM1 on SDA41 / SCL42 | `M5Pm1.h` | M5GFX `esp32s3_board_data.hpp:440-441` | vendor |
| PWR_CFG 0x06 bits CHG_EN, DCDC_EN, LDO_EN, BOOST_EN, LED_EN | `M5Pm1.h` | M5Unified `M5PM1_Class.inl:45-49`; datasheet | vendor |
| Shutdown command 0xA1 in SYS_CMD 0x0C | `M5Pm1.h` | M5Unified `M5PM1_Class.inl:50`; `src/M5PM1.h:374-378` | vendor |
| Button status 0x48: bit 7 event (read-clear), bit 0 level | `M5Pm1.h` | datasheet "BTN_Status (0x48)"; `src/M5PM1.h:306-312` | vendor |
| Button config 0x49: bit 7 download lock, bit 0 single-click reset off | `M5Pm1.h` | datasheet "BTN_CFG (0x49)"; `src/M5PM1.h:313-323` | vendor |
| Button config 2, 0x4A bit 0: double-click power-off off | `M5Pm1.h` | datasheet "BTN_CFG_2 (0x4A)"; `src/M5PM1.h:324-328` | vendor |
| Long press (download mode) is 2 s after reset, set by 0x49 bits 4:3 (11 = 4 s) | `M5Pm1.h` `BTN_LONG_*` | datasheet "BTN_CFG (0x49), Default 0x2A" and "PWR_BTN Button" | vendor |
| EPD_PWR is PM1 GPIO2, plain push-pull output, high = on, 10 ms settle | `PaperDiyBoard.h` | M5GFX `pmic_ops.hpp:192-199` | vendor |
| Charger status is PM1 GPIO3, low = charging | `PaperDiyBoard.h` | M5Unified `Power_Class.inl:4052-4057` | vendor |
| Side keys: key A GPIO4, key B GPIO3, active low | `BoardConfig.h` | M5Unified `M5Unified.inl:2009-2011`, `3135-3138` | vendor |
| Which physical key (top or bottom) is A or B | `BoardConfig.h` | none | UNSOURCED: first flash item 3 |
| Panel rotation 0 is the native landscape, rotation 2 is upside down | `BoardConfig.h`, orientation rule | M5GFX ships the device portrait (`rotation_offset = 3`, `esp32s3_board_data.hpp:1240`); our rotation numbers are our own | UNSOURCED: first flash item 2 |
| The red LED is on the PM1 LED_EN pin, switched by PWR_CFG bit 4 | `PaperDiyBoard.h` `setStatusLed` | the bit is real (M5Unified `M5PM1_Class.inl:119-123`); that the red LED sits on that pin is not in any file we read | UNSOURCED: schematic, first flash item 6 |
| Power button sampled every 40 ms | `PaperDiyBoard.h` `BUTTON_SAMPLE_MS` | none (an engineering choice; each PM1 read costs paced I2C transactions) | choice |
| Bring-up retried after 1 s | `PaperDiyBoard.h` `BOOT_RETRY_MS` | none | choice |
| `CHG_EN` must be set after each reset or the cell does not charge | `PaperDiyBoard.h` | datasheet "Auto-clears on download mode or reset events" (`src/M5PM1.h:123-133`) | vendor |
| Whether a read-back of `CHG_EN` proves charging | `PaperDiyBoard.h` | none | UNSOURCED: first flash item 9 |
| Hold marks 0.65 s and 1.65 s (side keys), the 3 s sleep hold | `InputManager.h` (`TWO_BUTTON_HOLD_MS`, `TWO_BUTTON_HOME_EXTRA_MS`), `PowerButtonTracker.h` (`POWER_HOLD_MS`) | the owner's spec (`SPEC-draft.md`, R6) | owner |
| 15 min idle, 3 min locked sleep, 5 min Wi-Fi idle | settings, `SyncSession` | the owner's spec (`SPEC-draft.md`, R6, R2, Decided 1) | owner |

When the first flash measures a fact, replace its `UNSOURCED` with the measurement: what was seen,
the date, and how.

## Display

`LgfxEpdDriver` (`FREEINK_DRIVER_LGFX_EPD`) with the config from
`freeink::paperDiyLgfxConfig()` (`libs/hardware/BoardPaperDIY`). The parallel bus
pins are the PaperS3's. Three things differ:

- **Panel supply.** EPD_PWR is the M5PM1's GPIO2, not an ESP pin. The config's
  `prepare` hook raises it (`paperdiy::enableEpdPower()`). The boost converter
  (GPIO46) and the panel signals are sequenced by the bus itself.
- **No output-enable pin.** The config passes "none". Earlier ports drove GPIO45
  as OE; it is MCLK on the I2S expansion connector, and M5GFX stopped driving it.
- **PM1 setup first.** `PaperDiyBoard.h::ensureBooted()` configures the PM1 before
  the first draw. The display, input and battery code all call it.

Bus speed is 16 MHz with line padding 8. `rotation` is 0, the SDK's native
landscape convention. M5GFX ships the device portrait (`offset_rotation=3`), so
confirm the orientation on hardware.

M5GFX needs octal PSRAM on this board, so the env sets `memory_type = dio_opi` (as `platformio.ini` does) and
`-DBOARD_HAS_PSRAM`, and pins M5GFX 0.3.1 or newer.

## Inputs and power

| Control | Wiring | Behavior |
|---|---|---|
| Key A | GPIO4, active low | factory layout: `up`. Flipped layout (the default): `down` |
| Key B | GPIO3, active low | factory layout: `down`. Flipped layout (the default): `up` |
| Both keys | | held 0.65 s = a power hold (the first version's spare sleep route; the firmware's lock hides it while locked) |
| Power button | PM1 only | physical level sampled every 40 ms. A short press is a one-tick `BTN_POWER` click on release. A hold of 3 s is reported once (`takePowerHoldReached`). A press already down at boot is ignored. |
| Status LED | PM1 `LED_EN` (PWR_CFG bit 4) | one red LED, on or off only (`setStatusLed`) |

Both the layout and the key order can be changed while the device runs. `PAPERDIY_FLIPPED` is
only the default: the firmware's Screen orientation setting calls
`FreeInkDisplay::setPanelRotation()` (the LovyanGFX driver turns the picture; the caller redraws
everything) and `InputManager::setKeysSwapped()` (trades which side key is up). The build default is
`PAPERDIY_FLIPPED=1` (set in `BoardConfig.h`). It turns the layout 180 degrees from the factory
one: the panel rotation goes from 0 to 2 and the two keys trade places, so the key nearer the
power button is always "up". Build with `-DPAPERDIY_FLIPPED=0` for the factory
layout. In either layout, a short press pages and a hold is back (up key) or confirm (down
key). Which physical key is A or B follows the vendor demo and has not been confirmed
against the printed key positions.

`ensureBooted()` has two tiers. The **essential** tier sets up EPD_PWR (PM1 GPIO2) as a push-pull
output; if that fails nothing can be drawn, so the whole bring-up is retried after one second, and the
display asks up to three times at start-up and logs an error line if the supply never comes up. The
**best-effort** tier has its own done flag per step and is retried about once a second until it works,
so a register that will not take its value never keeps the panel dark: capture and clear the wake
source, take the power button over (the single-click reset is disabled so clicks reach the firmware),
move the chip's long-press (download mode) delay from 2 s to 4 s, set `CHG_EN` (the PM1 clears it on
every reset and only charges while it is set), set up the charger status pin, and disable the PM1's
double-click power-off so two quick presses reach the firmware as two clicks. The chip's long-hold
download escape is kept. The LED bit is cleared once at the first bring-up, because the PM1 keeps
PWR_CFG across a reflash.

Every PM1 transfer holds the I2C bus lock (`I2cBusLock.h`, compiled in and enabled for the PaperDIY),
because arduino-esp32 3.3.11 `Wire` locks only its setup calls, and the main loop polls the power
button while the render task can read the battery. The two side keys go through a 10 ms lockout
(`KeyDebounce.h`) so contact bounce does not read as a quick release and a second press.

On the first flash the serial log gets one `[PM1]` line with the registers 0x04, 0x05 (as captured at
boot), 0x06, 0x12 and 0x48 to 0x4A, and a `[PWR]` line with the length of every power button press.
Paste those numbers into the facts table above.

| PM1 pin | Use |
|---|---|
| GPIO2 | EPD_PWR output, push-pull. The level is left alone at boot. |
| GPIO3 | Charger status input with pull-up, low = charging |

Shutdown is `m5pm1::requestShutdown()`.

## Other peripherals

- **PM1** on the internal bus, SDA41 / SCL42 (`M5Pm1.h`). `BatteryMonitor`'s PM1
  backend reads battery voltage and power source. Charging comes from the real
  charger status pin, not from "cable present".
- **microSD** over SPI: SCK39, MISO40, MOSI38, CS47. Card detect (GPIO48) is not
  used. There is no SD power gate.
- **Not supported:** touch, RTC, IMU, buzzer, frontlight. The two
  12-pin FPC expansion connectors (I2S and SPI) are not configured.

## Pending hardware validation

- Panel orientation (`LgfxEpdConfig.rotation`).
- The run-time panel turn (`setPanelRotation`) on the real panel: no tearing, no ghosting, and the
  firmware redraws every screen after it.
- Which physical key is A and which is B.
- That `CHG_EN` charges the cell over USB and the battery percentage matches.
- Panel supply behavior: the rail stays on between refreshes, as in M5GFX, and
  drops only through `paperdiy::setEpdPower(false)` or a PM1 shutdown.
- Refresh timing and ghosting with the stock waveforms.

## Tests

```sh
python3 libs/hardware/BoardConfig/test/host/run_paperdiy_boot.py
sh libs/hardware/InputManager/test/host/run_paperdiy.sh
sh libs/hardware/InputManager/test/host/run_press_timeline.sh
sh libs/hardware/InputManager/test/host/run_power_button_tracker.sh
sh libs/hardware/BoardPaperDIY/test/host/run_config.sh
REQUIRE_M5_SOURCES=1 python3 -m unittest libs/hardware/BoardPaperDIY/test/host/test_m5gfx_parity.py
```
