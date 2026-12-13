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

#include "I2cBusLock.h"
#include "M5Pm1.h"
#include "PaperDiyDiagnostics.h"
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

// Bring-up has two tiers. The essential tier is what the panel needs: the EPD_PWR pin set up as a
// push-pull output. If it fails, nothing can be drawn, so ensureBooted() reports false and the
// whole bring-up is tried again after BOOT_RETRY_MS.
//
// Everything else is best effort, each step with its own done flag: capture and clear the wake
// source, take over the power button, set the long-press delay, enable charging, set up the charger
// status pin, and turn off the double-click power-off. A register that will not take its value must
// not keep the panel dark, so a failed step is only retried, together with the other unfinished ones,
// about once a second (from ensureBooted(), which every PM1 helper calls).
struct BringUpState {
  bool essentialReady = false;
  bool essentialTried = false;
  unsigned long essentialTryMs = 0;

  bool optionalTried = false;
  unsigned long optionalTryMs = 0;
  bool wakeDone = false;
  bool buttonDone = false;
  bool chargeEnableDone = false;
  bool chargeStatusDone = false;
  bool doubleOffDone = false;

  bool optionalAllDone() const {
    return wakeDone && buttonDone && chargeEnableDone && chargeStatusDone && doubleOffDone;
  }
};

inline BringUpState& bringUpState() {
  static BringUpState state;
  return state;
}

inline bool setUpPanelSupplyPin() {
  using namespace m5pm1;
  // EPD_PWR: plain GPIO, push-pull output. The level is left alone, so a rail that is already
  // up stays up.
  return updateRegChecked(REG_GPIO_FUNC0, EPD_PWR_FUNC_MASK, 0) && updateRegChecked(REG_GPIO_DRV, EPD_PWR_PIN, 0) &&
         updateRegChecked(REG_GPIO_MODE, 0, EPD_PWR_PIN);
}

inline bool setUpChargerStatusPin() {
  using namespace m5pm1;
  // CHG_STAT: plain GPIO, input with pull-up.
  return updateRegChecked(REG_GPIO_FUNC0, CHG_STAT_FUNC_MASK, 0) && updateRegChecked(REG_GPIO_MODE, CHG_STAT_PIN, 0) &&
         updateRegChecked(REG_GPIO_PULL0, CHG_STAT_PULL_MASK, CHG_STAT_PULL_UP);
}

// Reads the wake source once and clears the latch only after it was captured, so a failed read does
// not lose it and a retry does not overwrite it.
inline bool captureAndClearWakeSource() {
  WakeState& wake = bootWakeState();
  if (!wake.valid) wake.valid = m5pm1::readWakeSource(&wake.source);
  return wake.valid && m5pm1::clearWakeSource();
}

inline void runOptionalSteps(unsigned long nowMs) {
  BringUpState& state = bringUpState();
  if (state.optionalAllDone() || (state.optionalTried && nowMs - state.optionalTryMs < BOOT_RETRY_MS)) return;
  const bool firstPass = !state.optionalTried;
  state.optionalTried = true;
  state.optionalTryMs = nowMs;
  using namespace m5pm1;
  // The button take-over and the long-press delay go together, and go first: until the delay is moved the PM1
  // resets the board into download mode at 2 s, before the 3 s sleep hold (M5Pm1.h, BTN_LONG_4S).
  if (!state.buttonDone) {
    state.buttonDone = configureAppPowerButton() && setDownloadHoldToFourSeconds();
    // Said once, so a retry every second does not flood the log.
    static bool warned = false;
    if (!state.buttonDone && !warned) {
      warned = true;
      Serial.printf(
          "[PM1] WARNING: the long-press delay is not set yet; a 2 s hold resets the board into download mode\n");
    }
  }
  // The PM1 keeps PWR_CFG across a reflash, so an LED left on by the last firmware would stay on. Once
  // only: a retry must not cut a pattern that is running.
  if (firstPass) updateReg(REG_PWR_CFG, LED_EN, 0);
  if (!state.wakeDone) state.wakeDone = captureAndClearWakeSource();
  // The PM1 only charges when CHG_EN is set, and clears it on every reset.
  if (!state.chargeEnableDone) state.chargeEnableDone = updateRegChecked(REG_PWR_CFG, 0, CHG_EN);
  if (!state.chargeStatusDone) state.chargeStatusDone = setUpChargerStatusPin();
  // Two quick presses should reach the firmware as two clicks, not cut the power.
  if (!state.doubleOffDone) state.doubleOffDone = disableDoubleClickPowerOff();
}

// Reads the registers the first flash needs to see (PaperDiyDiagnostics.h). The wake source was cleared at
// bring-up, so the value captured then is reported.
inline bool readSnapshot(Pm1Snapshot* out) {
  if (!out) return false;
  using namespace m5pm1;
  Pm1Snapshot snap;
  snap.wakeSrc = bootWakeState().source;
  if (!readReg(REG_PWR_SRC, &snap.pwrSrc) || !readReg(REG_PWR_CFG, &snap.pwrCfg) ||
      !readReg(REG_GPIO_IN, &snap.gpioIn) || !readReg(REG_BTN_STATUS, &snap.btnStatus) ||
      !readReg(REG_BTN_CFG_1, &snap.btnCfg1) || !readReg(REG_BTN_CFG_2, &snap.btnCfg2)) {
    return false;
  }
  *out = snap;
  return true;
}

// Prints the register snapshot to the serial log when the best-effort steps have all worked: at once, and
// twice more later, in case no serial monitor was attached yet (SnapshotSchedule).
inline void logSnapshotWhenDue() {
  static SnapshotSchedule schedule;
  if (!schedule.due(millis())) return;
  Pm1Snapshot snap;
  char line[160];
  if (readSnapshot(&snap)) {
    formatSnapshot(snap, line, sizeof(line));
    Serial.printf("[PM1] %s\n", line);
  } else {
    Serial.printf("[PM1] register snapshot could not be read\n");
  }
}

// Idempotent. Returns true once the panel supply pin is set up. A failure of that tier is retried
// after BOOT_RETRY_MS rather than cached, so a PM1 that was briefly busy does not leave the panel
// unpowered for the whole session. The best-effort tier is attempted on the same schedule.
inline bool ensureBooted() {
  // The main task and the render task both call this, and the state below is plain data: hold the (recursive)
  // bus lock for the whole pass so two callers cannot run a step twice. It does nothing until the lock is
  // enabled a few lines down, on the first call, which runs in setup() before the render task exists.
  const I2cBusLock lock;
  BringUpState& state = bringUpState();
  const unsigned long now = millis();
  if (!state.essentialReady) {
    // The first call runs in setup(), before the render task exists; from here every PM1 transfer is locked.
    enableI2cBusLock();
    if (state.essentialTried && now - state.essentialTryMs < BOOT_RETRY_MS) return false;
    state.essentialTried = true;
    state.essentialTryMs = now;
    m5pm1::beginBus();
    state.essentialReady = setUpPanelSupplyPin();
    if (!state.essentialReady) return false;
  }
  runOptionalSteps(now);
  if (state.optionalAllDone()) logSnapshotWhenDue();
  return true;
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

// Attempts the display makes to get the panel supply at start-up. Source: our choice. One try is
// not enough because ensureBooted() will not touch a PM1 that just failed for BOOT_RETRY_MS.
constexpr int EPD_POWER_ATTEMPTS = 3;

// What the display asks for once at start-up: the panel supply, with a pause and another go after
// a failure, so a PM1 that was still busy does not leave the panel dark for the whole session.
// Blocks for at most (EPD_POWER_ATTEMPTS - 1) * BOOT_RETRY_MS.
inline bool enableEpdPowerWithRetries() {
  for (int attempt = 1;; ++attempt) {
    if (enableEpdPower()) return true;
    if (attempt >= EPD_POWER_ATTEMPTS) return false;
    delay(BOOT_RETRY_MS);
  }
}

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
  bool pressed = false;
  const bool ok = readPowerButtonPressed(&pressed);
  if (ok) {
    // The measured hold times settle the UNSOURCED hold figures at the first flash.
    static PressTimer timer;
    const unsigned long heldMs = timer.update(nowMs, pressed);
    if (heldMs > 0) Serial.printf("[PWR] power button released after %lu ms\n", heldMs);
  }
  return tracker.update(nowMs, pressed, ok);
}

}  // namespace paperdiy
}  // namespace freeink
