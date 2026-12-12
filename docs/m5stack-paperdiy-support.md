# M5Stack PaperDIY (K159)

The PaperDIY is an ESP32-S3-WROOM-1 N16R8 board (16 MB flash, 8 MB octal PSRAM)
with the same **ED047TC1 960×540 16-gray** parallel panel as the
[PaperS3](m5stack-papers3-support.md). M5Stack lists no touch, RTC, IMU, speaker or
microphone (the RTC is not yet confirmed on the schematic). Input is two side keys
plus a power button that only the M5PM1 power chip sees. The battery is 140 mAh and
M5Stack quotes about 41 mA typical draw, peaking at 161 mA.

Pin sources: M5GFX `board_M5PaperDIY` autodetect and M5Unified's board tables.
`libs/hardware/BoardPaperDIY/test/host/test_m5gfx_parity.py` compares them with
this profile at a pinned release, so a pin M5Stack corrects shows up as a test
failure.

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

M5GFX needs octal PSRAM on this board, so the env sets `memory_type = qio_opi` and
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

`ensureBooted()` takes the power button over: the PM1's single-click reset is disabled so
clicks reach the firmware, and its hardware long-hold download escape is kept. It sets
`CHG_EN` (the PM1 clears it on every reset and only charges while it is
set), and configures the two PM1 GPIOs below. A failed bring-up is retried after one
second rather than cached. After a good bring-up it also tries, once and without failing
the boot, to disable the PM1's double-click power-off so two quick presses reach the
firmware as two clicks.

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
- **Not supported:** touch, RTC, IMU, buzzer, frontlight, status LED. The two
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
