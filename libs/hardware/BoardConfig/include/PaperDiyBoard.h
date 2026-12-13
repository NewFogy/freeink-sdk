#pragma once

// M5Stack PaperDIY (K159) board bring-up over the M5PM1 PMIC.
//
// Three things sit behind the PM1 instead of on ESP GPIOs: the panel supply
// (EPD_PWR = PM1 GPIO2), the charger status (CHG_STAT = PM1 GPIO3, low = charging)
// and the power button. The display, input and battery code each call
// ensureBooted() before touching them; whichever runs first sets the board up.
// Header-only and compiled only for PaperDIY builds.
//
// Register sequence follows M5GFX board_M5PaperDIY and M5Unified's PaperDIY
// power setup, plus CHG_EN, which the PM1 clears on every reset.

#include <Arduino.h>

#include "M5Pm1.h"
#include "PowerButtonTracker.h"

namespace freeink {
namespace paperdiy {

// Source: M5GFX src/board_detect/m5/pmic_ops.hpp:192-199 (GPIO2 = mask 0x04, function field 0x30 in 0x16);
// M5Unified src/utility/power/Power_Class.inl:4052-4057 (charger status on PM1 GPIO3, low = charging);
// two bits per GPIO and pull code 01 = pull-up: datasheet GPIO registers, src/M5PM1.h:193-206.
constexpr uint8_t EPD_PWR_PIN = 1 << 2;       // PM1 GPIO2 -> EPD_PWR
constexpr uint8_t EPD_PWR_FUNC_MASK = 0x30;   // GPIO2 function field in REG_GPIO_FUNC0 (0 = plain GPIO)
constexpr uint8_t CHG_STAT_PIN = 1 << 3;      // PM1 GPIO3 <- charger status, low = charging
constexpr uint8_t CHG_STAT_FUNC_MASK = 0xC0;  // GPIO3 function field
constexpr uint8_t CHG_STAT_PULL_MASK = 0xC0;  // GPIO3 field in REG_GPIO_PULL0
constexpr uint8_t CHG_STAT_PULL_UP = 0x40;

// A failed bring-up is retried, but not on every call.
constexpr unsigned long BOOT_RETRY_MS = 1000;      // Source: our choice
constexpr unsigned long BUTTON_SAMPLE_MS = 40;     // Source: our choice. Each PM1 read costs paced I2C transactions
constexpr unsigned long EPD_POWER_SETTLE_MS = 10;  // Source: M5GFX pmic_ops.hpp:198 (delay_ms(10) after EPD_PWR)

// Wake source the PM1 latched before the firmware cleared it. Read once so the
// consumer can still tell how the board woke.
struct WakeState {
  uint8_t source = 0;
  bool valid = false;
};

inline WakeState& bootWakeState() {
  static WakeState state;
  return state;
}

// Two quick presses should reach the firmware as two clicks, so the PM1's own double-click
// power-off is switched off. It is a convenience, not a boot requirement: a failed write is
// tried again about once a second (from the button poll) until it works.
struct DoubleOffState {
  bool done = false;
  bool tried = false;
  unsigned long lastTryMs = 0;
};

inline DoubleOffState& doubleOffState() {
  static DoubleOffState state;
  return state;
}

inline void tryDisableDoubleOff(unsigned long nowMs) {
  DoubleOffState& state = doubleOffState();
  if (state.done || (state.tried && nowMs - state.lastTryMs < BOOT_RETRY_MS)) return;
  state.tried = true;
  state.lastTryMs = nowMs;
  state.done = m5pm1::disableDoubleClickPowerOff();
}

// Idempotent. Returns true once the PM1 is configured. A failure is retried after
// BOOT_RETRY_MS rather than cached, so a PM1 that was briefly busy does not leave
// the panel unpowered for the whole session.
inline bool ensureBooted() {
  static bool ready = false;
  static bool attempted = false;
  static unsigned long lastAttemptMs = 0;
  if (ready) return true;
  const unsigned long now = millis();
  if (attempted && now - lastAttemptMs < BOOT_RETRY_MS) return false;
  attempted = true;
  lastAttemptMs = now;

  using namespace m5pm1;
  beginBus();
  WakeState& wake = bootWakeState();
  if (!wake.valid) wake.valid = readWakeSource(&wake.source);
  // Clear the latch only once it was captured, so a failed read does not lose it.
  const bool wakeHandled = wake.valid && clearWakeSource();
  ready = wakeHandled && configureAppPowerButton() && setDownloadHoldToFourSeconds() &&
          // The PM1 only charges when CHG_EN is set, and clears it on every reset.
          updateRegChecked(REG_PWR_CFG, 0, CHG_EN) &&
          // EPD_PWR: plain GPIO, push-pull output. The level is left alone, so a rail
          // that is already up stays up.
          updateRegChecked(REG_GPIO_FUNC0, EPD_PWR_FUNC_MASK, 0) && updateRegChecked(REG_GPIO_DRV, EPD_PWR_PIN, 0) &&
          updateRegChecked(REG_GPIO_MODE, 0, EPD_PWR_PIN) &&
          // CHG_STAT: plain GPIO, input with pull-up.
          updateRegChecked(REG_GPIO_FUNC0, CHG_STAT_FUNC_MASK, 0) && updateRegChecked(REG_GPIO_MODE, CHG_STAT_PIN, 0) &&
          updateRegChecked(REG_GPIO_PULL0, CHG_STAT_PULL_MASK, CHG_STAT_PULL_UP);
  // The panel supply and the charger matter more, so a failure here never fails the boot.
  if (ready) tryDisableDoubleOff(now);
  return ready;
}

// Raise or drop the panel supply. The boost converter (ESP GPIO46) and the panel
// signals are sequenced by the display bus, not here.
inline bool setEpdPower(bool enabled) {
  if (!ensureBooted()) return false;
  const bool written =
      m5pm1::updateRegChecked(m5pm1::REG_GPIO_OUT, enabled ? 0 : EPD_PWR_PIN, enabled ? EPD_PWR_PIN : 0);
  if (written && enabled) delay(EPD_POWER_SETTLE_MS);
  return written;
}

inline bool enableEpdPower() { return setEpdPower(true); }

// Charger status. Returns false when the PM1 could not be read, so a bus error is
// never reported as "not charging".
inline bool readCharging(bool* charging) {
  if (!charging || !ensureBooted()) return false;
  uint8_t inputs = 0;
  if (!m5pm1::readReg(m5pm1::REG_GPIO_IN, &inputs)) return false;
  *charging = (inputs & CHG_STAT_PIN) == 0;
  return true;
}

// Physical level of the power button (true = held down). Returns false when the PM1
// could not be read, so a bus error is never taken for "released".
inline bool readPowerButtonPressed(bool* pressed) {
  if (!pressed || !ensureBooted()) return false;
  uint8_t status = 0;
  if (!m5pm1::readButtonStatus(&status)) return false;
  *pressed = (status & m5pm1::BTN_PRESSED) != 0;
  return true;
}

// The board's one red LED. It is on or off only: no brightness, no colour.
inline bool setStatusLed(bool on) {
  if (!ensureBooted()) return false;
  return m5pm1::updateRegChecked(m5pm1::REG_PWR_CFG, on ? 0 : m5pm1::LED_EN, on ? m5pm1::LED_EN : 0);
}

// Samples the power button level at most every BUTTON_SAMPLE_MS and turns it into
// click and hold events. Between samples it reports only whether the button is down.
// The PM1 click event bit is not used: the held level gives clicks and holds alike.
inline PowerButtonEvents pollPowerButton(unsigned long nowMs) {
  static PowerButtonTracker tracker;
  static bool sampled = false;
  static unsigned long lastSampleMs = 0;
  if (sampled && nowMs - lastSampleMs < BUTTON_SAMPLE_MS) {
    PowerButtonEvents idle;
    idle.down = tracker.down();
    return idle;
  }
  sampled = true;
  lastSampleMs = nowMs;
  tryDisableDoubleOff(nowMs);
  bool pressed = false;
  const bool ok = readPowerButtonPressed(&pressed);
  return tracker.update(nowMs, pressed, ok);
}

}  // namespace paperdiy
}  // namespace freeink
