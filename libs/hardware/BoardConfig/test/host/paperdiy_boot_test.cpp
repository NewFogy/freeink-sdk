// PaperDIY bring-up (PaperDiyBoard.h) against a model M5PM1.
// The bring-up keeps its state in function statics, so each scenario is its own run.
#include <Arduino.h>
#include <PaperDiyBoard.h>

#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#define CHECK(cond)                                                                       \
  do {                                                                                    \
    if (!(cond)) {                                                                        \
      (void)std::fprintf(stderr, "%s:%d: check failed: %s\n", __FILE__, __LINE__, #cond); \
      std::abort();                                                                       \
    }                                                                                     \
  } while (0)

namespace {
namespace pm1 = freeink::m5pm1;
namespace board = freeink::paperdiy;

constexpr uint8_t PM1_ADDR = 0x6E;

std::array<uint8_t, 256> regs{};
unsigned long nackUntil = 0;  // the PM1 NACKs everything until hostMillis reaches this
int failWriteAt = 0;          // fail the Nth register write (counted from 1); 0 = never
int writeCount = 0;
int failReadsOfReg = -1;    // reads of this register fail; -1 = none
int stuckWriteReg = -1;     // writes to this register are accepted but ignored; -1 = none
int failWritesToReg = -1;   // every write to this register is refused (a NACK); -1 = none
int btnCfgWrites = 0;       // writes seen to REG_BTN_CFG_1
int failBtnCfgWriteAt = 0;  // refuse the Nth write to REG_BTN_CFG_1 (counted from 1); 0 = never
unsigned busOperations = 0;
}  // namespace

bool hostI2cWrite(uint8_t addr, const std::vector<uint8_t>& bytes) {
  ++busOperations;
  if (addr != PM1_ADDR || hostMillis < nackUntil) return false;
  if (bytes.size() < 2) return true;
  if (++writeCount == failWriteAt) return false;
  if (bytes[0] == failWritesToReg) return false;
  if (bytes[0] == pm1::REG_BTN_CFG_1 && ++btnCfgWrites == failBtnCfgWriteAt) return false;
  if (bytes[0] == stuckWriteReg) return true;
  for (size_t i = 1; i < bytes.size(); ++i) regs[bytes[0] + i - 1] = bytes[i];
  return true;
}

bool hostI2cRead(uint8_t addr, uint8_t reg, uint8_t* out, size_t length) {
  ++busOperations;
  if (addr != PM1_ADDR || hostMillis < nackUntil) return false;
  if (reg == failReadsOfReg) return false;
  for (size_t i = 0; i < length; ++i) out[i] = regs[reg + i];
  if (reg == pm1::REG_BTN_STATUS) regs[reg] &= ~pm1::BTN_EVENT;  // the event bit is read-clear
  return true;
}

namespace {
// BTN_CFG_1 reset value 0x2A: double-click gap 250 ms, long press 2 s, single click 250 ms.
// Source: M5PM1 datasheet (EN) p.25-26, BTN_CFG (0x49), "Default: 0x2A".
constexpr uint8_t BTN_CFG_1_DEFAULT = 0x2A;
constexpr uint8_t BTN_CFG_1_CLICK_AND_DOUBLE_FIELDS = 0x66;  // [6:5] and [2:1]
constexpr uint8_t GPIO2 = board::EPD_PWR_PIN;
constexpr uint8_t GPIO3 = board::CHG_STAT_PIN;

void healthy() {
  regs[pm1::REG_WAKE_SRC] = 0x20;
  regs[pm1::REG_GPIO_FUNC0] = 0xFF;  // every GPIO starts on an alternate function
  regs[pm1::REG_GPIO_MODE] = GPIO3;  // CHG_STAT starts as an output
  regs[pm1::REG_GPIO_DRV] = 0xFF;    // open drain
  regs[pm1::REG_BTN_CFG_1] = pm1::BTN_DOWNLOAD_LOCK | BTN_CFG_1_DEFAULT;
  regs[pm1::REG_I2C_CFG] = 0x1F;  // idle sleep enabled
  regs[pm1::REG_WDT_CNT] = 0x10;  // watchdog armed

  CHECK(board::ensureBooted());
  CHECK(board::ensureBooted());  // idempotent

  CHECK(board::bootWakeState().valid && board::bootWakeState().source == 0x20);
  CHECK(regs[pm1::REG_WAKE_SRC] == 0);
  CHECK((regs[pm1::REG_PWR_CFG] & pm1::CHG_EN) != 0);

  CHECK((regs[pm1::REG_GPIO_FUNC0] & board::EPD_PWR_FUNC_MASK) == 0);
  CHECK((regs[pm1::REG_GPIO_MODE] & GPIO2) != 0);  // EPD_PWR is an output
  CHECK((regs[pm1::REG_GPIO_DRV] & GPIO2) == 0);   // push-pull
  CHECK((regs[pm1::REG_GPIO_OUT] & GPIO2) == 0);   // and stays low until the display asks

  CHECK((regs[pm1::REG_GPIO_FUNC0] & board::CHG_STAT_FUNC_MASK) == 0);
  CHECK((regs[pm1::REG_GPIO_MODE] & GPIO3) == 0);  // CHG_STAT is an input
  CHECK((regs[pm1::REG_GPIO_PULL0] & board::CHG_STAT_PULL_MASK) == board::CHG_STAT_PULL_UP);

  // Unrelated GPIOs keep their configuration.
  CHECK((regs[pm1::REG_GPIO_FUNC0] & 0x0F) == 0x0F);
  CHECK((regs[pm1::REG_GPIO_DRV] & ~GPIO2) == (0xFF & ~GPIO2));

  CHECK((regs[pm1::REG_BTN_CFG_1] & pm1::BTN_SINGLE_RESET_DISABLE) != 0);
  CHECK((regs[pm1::REG_BTN_CFG_1] & pm1::BTN_DOWNLOAD_LOCK) == 0);
  // The chip's long press (download mode) must come later than the 3 s sleep hold: 2 s is the
  // reset default, so the board sets the longest delay, 4 s, and leaves the other timings alone.
  CHECK((regs[pm1::REG_BTN_CFG_1] & pm1::BTN_LONG_MASK) == pm1::BTN_LONG_4S);
  CHECK((regs[pm1::REG_BTN_CFG_1] & BTN_CFG_1_CLICK_AND_DOUBLE_FIELDS) ==
        (BTN_CFG_1_DEFAULT & BTN_CFG_1_CLICK_AND_DOUBLE_FIELDS));
  // A fast double press must reach the firmware as two clicks, not cut the power.
  CHECK((regs[pm1::REG_BTN_CFG_2] & pm1::BTN_DOUBLE_OFF_DISABLE) != 0);
  CHECK(regs[pm1::REG_I2C_CFG] == 0 && regs[pm1::REG_WDT_CNT] == 0);
}

// The PM1 keeps PWR_CFG across a reflash, so an LED left on by the last firmware would stay on.
// Bring-up switches it off once, and leaves the other power bits alone.
void ledIsOffAfterBringUp() {
  regs[pm1::REG_PWR_CFG] = pm1::LED_EN | pm1::DCDC_EN;
  CHECK(board::ensureBooted());
  CHECK((regs[pm1::REG_PWR_CFG] & pm1::LED_EN) == 0);
  CHECK((regs[pm1::REG_PWR_CFG] & pm1::DCDC_EN) != 0);
  // Not again later: a pattern that is running must not be cut by a retry.
  CHECK(board::setStatusLed(true));
  hostMillis += board::BOOT_RETRY_MS * 3;
  CHECK(board::ensureBooted());
  CHECK((regs[pm1::REG_PWR_CFG] & pm1::LED_EN) != 0);
}

// What the first flash prints so the facts marked UNSOURCED can be settled with numbers.
void snapshotTextListsTheRegisters() {
  freeink::Pm1Snapshot snap;
  snap.pwrSrc = 0x01;
  snap.wakeSrc = 0x04;
  snap.pwrCfg = 0x0F;
  snap.gpioIn = 0x08;
  snap.btnStatus = 0x80;
  snap.btnCfg1 = 0x3B;
  snap.btnCfg2 = 0x01;
  char text[160];
  const int length = freeink::formatSnapshot(snap, text, sizeof(text));
  CHECK(length > 0 && static_cast<size_t>(length) == std::strlen(text));
  CHECK(std::strcmp(text,
                    "PM1 pwr_src=0x01 wake=0x04 pwr_cfg=0x0F gpio_in=0x08 btn_status=0x80 btn_cfg1=0x3B "
                    "btn_cfg2=0x01") == 0);
  char tiny[8];
  CHECK(freeink::formatSnapshot(snap, tiny, sizeof(tiny)) > 0);  // cut, never overrun
  CHECK(std::strlen(tiny) == 7);
}

void snapshotReadsTheRealRegisters() {
  regs[pm1::REG_PWR_SRC] = 0x02;
  regs[pm1::REG_PWR_CFG] = 0x1F;
  regs[pm1::REG_GPIO_IN] = 0x08;
  regs[pm1::REG_BTN_STATUS] = 0x01;
  regs[pm1::REG_BTN_CFG_1] = 0x2A;
  regs[pm1::REG_BTN_CFG_2] = 0x00;
  freeink::Pm1Snapshot snap;
  CHECK(board::readSnapshot(&snap));
  CHECK(snap.pwrSrc == 0x02 && snap.pwrCfg == 0x1F && snap.gpioIn == 0x08);
  CHECK(snap.btnStatus == 0x01 && snap.btnCfg2 == 0x00);
  CHECK(snap.btnCfg1 == 0x2A);  // exactly what the chip holds; the snapshot changes nothing
  CHECK(!board::readSnapshot(nullptr));
}

// The first line prints a few ms after boot, before a serial monitor has attached, so it is lost. The same
// snapshot is printed again later, twice, so the first flash can still read the registers.
void snapshotIsPrintedAgainAfterTheMonitorAttaches() {
  freeink::SnapshotSchedule schedule;
  CHECK(schedule.due(100));  // right away
  CHECK(!schedule.due(150));
  CHECK(!schedule.due(100 + freeink::SNAPSHOT_REPEAT_MS[0] - 1));
  CHECK(schedule.due(100 + freeink::SNAPSHOT_REPEAT_MS[0]));
  CHECK(!schedule.due(100 + freeink::SNAPSHOT_REPEAT_MS[0] + 1));
  CHECK(!schedule.due(100 + freeink::SNAPSHOT_REPEAT_MS[1] - 1));
  CHECK(schedule.due(100 + freeink::SNAPSHOT_REPEAT_MS[1]));
  CHECK(!schedule.due(100 + 10 * freeink::SNAPSHOT_REPEAT_MS[1]));  // and then never again
  // The millisecond counter may wrap between the prints.
  freeink::SnapshotSchedule wrapping;
  const unsigned long start = static_cast<unsigned long>(0) - 1000UL;
  CHECK(wrapping.due(start));
  CHECK(wrapping.due(start + freeink::SNAPSHOT_REPEAT_MS[0]));
}

void snapshotFailsWhenTheBusDoes() {
  CHECK(board::ensureBooted());
  failReadsOfReg = pm1::REG_GPIO_IN;
  freeink::Pm1Snapshot snap;
  CHECK(!board::readSnapshot(&snap));
}

// How long each power button press lasted, for the log: the numbers that settle the hold timings.
void pressTimerReportsTheHeldTime() {
  freeink::PressTimer timer;
  CHECK(timer.update(0, false) == 0);
  CHECK(timer.update(100, true) == 0);
  CHECK(timer.update(2600, true) == 0);
  CHECK(timer.update(3100, false) == 3000);  // reported once, on release
  CHECK(timer.update(3200, false) == 0);
  CHECK(timer.update(4000, true) == 0);
  CHECK(timer.update(4050, false) == 50);
}

void pressTimerIgnoresAPressAlreadyDownAtStart() {
  freeink::PressTimer timer;
  CHECK(timer.update(0, true) == 0);  // the click that turned the board on
  CHECK(timer.update(900, false) == 0);
  CHECK(timer.update(1000, true) == 0);
  CHECK(timer.update(1200, false) == 200);
}

void epdPower() {
  regs[pm1::REG_GPIO_OUT] = 0xA0;  // other outputs must survive
  CHECK(board::setEpdPower(true));
  CHECK((regs[pm1::REG_GPIO_OUT] & GPIO2) != 0);
  CHECK((regs[pm1::REG_GPIO_OUT] & ~GPIO2) == 0xA0);
  CHECK(hostMillis >= board::EPD_POWER_SETTLE_MS);

  const unsigned long before = hostMillis;
  CHECK(board::setEpdPower(false));
  CHECK((regs[pm1::REG_GPIO_OUT] & GPIO2) == 0);
  CHECK((regs[pm1::REG_GPIO_OUT] & ~GPIO2) == 0xA0);
  CHECK(hostMillis == before);  // no settle delay when switching off

  CHECK(board::enableEpdPower());
  CHECK((regs[pm1::REG_GPIO_OUT] & GPIO2) != 0);
}

void litRailStaysUp() {
  regs[pm1::REG_GPIO_OUT] = GPIO2;  // a rail left up by an earlier boot stage
  CHECK(board::ensureBooted());
  CHECK((regs[pm1::REG_GPIO_OUT] & GPIO2) != 0);
}

void retriesAfterFailure() {
  regs[pm1::REG_WAKE_SRC] = 0x04;
  nackUntil = 600;
  CHECK(!board::ensureBooted());
  const unsigned busAfterFirstTry = busOperations;

  // Calls inside the retry window must not hammer the bus.
  hostMillis = 300;
  CHECK(!board::ensureBooted());
  CHECK(!board::setEpdPower(true));
  CHECK(busOperations == busAfterFirstTry);

  // Past the window, and with the PM1 answering again, bring-up succeeds.
  hostMillis = board::BOOT_RETRY_MS + 100;
  CHECK(board::ensureBooted());
  CHECK(board::bootWakeState().valid && board::bootWakeState().source == 0x04);
  CHECK((regs[pm1::REG_PWR_CFG] & pm1::CHG_EN) != 0);
}

// The panel supply and the charger status pin are all the display needs. Everything else (wake
// source, button config, charging, double-click switch) is best effort: a register that will not
// take its value must never keep the panel dark. Each one is retried on its own.
void buttonConfigFailureDoesNotKeepThePanelDark() {
  regs[pm1::REG_WAKE_SRC] = 0x20;
  regs[pm1::REG_BTN_CFG_1] = BTN_CFG_1_DEFAULT;
  failWritesToReg = pm1::REG_BTN_CFG_1;
  CHECK(board::ensureBooted());
  CHECK(board::setEpdPower(true));
  CHECK((regs[pm1::REG_GPIO_OUT] & GPIO2) != 0);
  CHECK((regs[pm1::REG_PWR_CFG] & pm1::CHG_EN) != 0);  // the rest of the setup still ran
  CHECK(board::bootWakeState().valid && board::bootWakeState().source == 0x20);
  CHECK(regs[pm1::REG_WAKE_SRC] == 0);
  CHECK((regs[pm1::REG_BTN_CFG_1] & pm1::BTN_LONG_MASK) != pm1::BTN_LONG_4S);

  failWritesToReg = -1;
  hostMillis += board::BOOT_RETRY_MS;
  CHECK(board::ensureBooted());  // the retry
  CHECK((regs[pm1::REG_BTN_CFG_1] & pm1::BTN_SINGLE_RESET_DISABLE) != 0);
  CHECK((regs[pm1::REG_BTN_CFG_1] & pm1::BTN_LONG_MASK) == pm1::BTN_LONG_4S);
  CHECK(board::bootWakeState().source == 0x20);  // the captured source is not overwritten
}

void chargeEnableFailureDoesNotKeepThePanelDark() {
  failWritesToReg = pm1::REG_PWR_CFG;
  CHECK(board::ensureBooted());
  CHECK((regs[pm1::REG_PWR_CFG] & pm1::CHG_EN) == 0);
  CHECK(board::setEpdPower(true));
  failWritesToReg = -1;
  hostMillis += board::BOOT_RETRY_MS;
  CHECK(board::ensureBooted());
  CHECK((regs[pm1::REG_PWR_CFG] & pm1::CHG_EN) != 0);
}

void chargerStatusSetupFailureDoesNotKeepThePanelDark() {
  failWritesToReg = pm1::REG_GPIO_PULL0;
  CHECK(board::ensureBooted());
  CHECK(board::setEpdPower(true));
  failWritesToReg = -1;
  hostMillis += board::BOOT_RETRY_MS;
  CHECK(board::ensureBooted());
  CHECK((regs[pm1::REG_GPIO_PULL0] & board::CHG_STAT_PULL_MASK) == board::CHG_STAT_PULL_UP);
}

// Without the panel supply pin nothing can be drawn, so this one does fail the bring-up, and
// is tried again after the pause.
void panelSupplySetupFailureIsRetried() {
  failWritesToReg = pm1::REG_GPIO_MODE;
  CHECK(!board::ensureBooted());
  CHECK(!board::setEpdPower(true));
  failWritesToReg = -1;
  hostMillis += board::BOOT_RETRY_MS;
  CHECK(board::ensureBooted());
  CHECK(board::setEpdPower(true));
  CHECK((regs[pm1::REG_GPIO_OUT] & GPIO2) != 0);
}

// The display asks for the panel supply once at start-up. A PM1 that is still busy at that moment must
// not leave the panel dark for the whole session, so the request waits and tries again.
void displayRequestRetriesThePanelSupply() {
  nackUntil = 1500;  // the PM1 answers again after 1.5 s
  CHECK(board::enableEpdPowerWithRetries());
  CHECK((regs[pm1::REG_GPIO_OUT] & GPIO2) != 0);
  CHECK(hostMillis >= 2000);  // it waited between the attempts
}

void displayRequestGivesUpAfterThreeAttempts() {
  nackUntil = static_cast<unsigned long>(-1);
  CHECK(!board::enableEpdPowerWithRetries());
  CHECK(hostMillis >= 2 * board::BOOT_RETRY_MS);
  CHECK(hostMillis < 4 * board::BOOT_RETRY_MS);  // three attempts, two waits, no more
}

// The long-press delay is a safety setting: without it the chip enters download mode during
// the 3 s sleep hold. If only that write fails it is tried again.
void longPressFailureIsRetried() {
  regs[pm1::REG_BTN_CFG_1] = BTN_CFG_1_DEFAULT;
  failBtnCfgWriteAt = 2;  // 1 = the button take-over, 2 = the long-press delay
  CHECK(board::ensureBooted());
  CHECK((regs[pm1::REG_BTN_CFG_1] & pm1::BTN_LONG_MASK) != pm1::BTN_LONG_4S);
  hostMillis += board::BOOT_RETRY_MS;
  CHECK(board::ensureBooted());
  CHECK((regs[pm1::REG_BTN_CFG_1] & pm1::BTN_LONG_MASK) == pm1::BTN_LONG_4S);
}

void wakeSourceReadFailureIsNotCleared() {
  regs[pm1::REG_WAKE_SRC] = 0x20;
  failReadsOfReg = pm1::REG_WAKE_SRC;
  CHECK(board::ensureBooted());  // the wake source is only information
  CHECK(!board::bootWakeState().valid);
  CHECK(regs[pm1::REG_WAKE_SRC] == 0x20);  // never cleared unseen

  failReadsOfReg = -1;
  hostMillis += board::BOOT_RETRY_MS;
  CHECK(board::ensureBooted());
  CHECK(board::bootWakeState().valid && board::bootWakeState().source == 0x20);
  CHECK(regs[pm1::REG_WAKE_SRC] == 0);
}

void charging() {
  bool value = false;
  regs[pm1::REG_GPIO_IN] = 0x00;  // CHG_STAT low
  CHECK(board::readCharging(&value) && value);
  regs[pm1::REG_GPIO_IN] = GPIO3;  // CHG_STAT high
  CHECK(board::readCharging(&value) && !value);
  regs[pm1::REG_GPIO_IN] = static_cast<uint8_t>(~GPIO3);  // other inputs high, CHG_STAT low
  CHECK(board::readCharging(&value) && value);
  CHECK(!board::readCharging(nullptr));

  // A bus error is "unknown", never "not charging".
  value = true;
  failReadsOfReg = pm1::REG_GPIO_IN;
  CHECK(!board::readCharging(&value));
  CHECK(value);  // the caller's value is untouched
}

// Samples the PM1 button at `at` with the level held `down`; returns what the poll reported.
freeink::PowerButtonEvents sample(unsigned long at, bool down) {
  regs[pm1::REG_BTN_STATUS] = down ? pm1::BTN_PRESSED : 0;
  return board::pollPowerButton(at);
}

void powerButton() {
  CHECK(!sample(1000, false).clicked);  // the first sample is taken at once
  const auto press = sample(1100, true);
  CHECK(press.pressStarted && press.down && !press.clicked);
  const auto release = sample(1200, false);
  CHECK(release.clicked && !release.down);
  CHECK(!sample(1300, false).clicked);

  // A press held to the hold mark reports it once and is not a click.
  sample(2000, true);
  CHECK(sample(2000 + freeink::POWER_HOLD_MS, true).holdReached);
  CHECK(!sample(2000 + freeink::POWER_HOLD_MS + board::BUTTON_SAMPLE_MS, true).holdReached);
  CHECK(!sample(2000 + freeink::POWER_HOLD_MS + 500, false).clicked);
}

void powerButtonIsRateLimited() {
  sample(1000, false);
  const unsigned busBefore = busOperations;
  const auto early = sample(1000 + board::BUTTON_SAMPLE_MS - 1, true);  // too soon: no bus traffic
  CHECK(busOperations == busBefore);
  CHECK(!early.pressStarted && !early.clicked);
  CHECK(sample(1000 + board::BUTTON_SAMPLE_MS, true).pressStarted);  // the next poll sees it
  // Between samples the answer is still "held", so the caller's LED stays on.
  CHECK(sample(1000 + board::BUTTON_SAMPLE_MS + 5, true).down);
  CHECK(sample(1000 + 2 * board::BUTTON_SAMPLE_MS, false).clicked);
  CHECK(!sample(1000 + 2 * board::BUTTON_SAMPLE_MS + 5, true).down);  // released, and not re-read yet
}

void powerButtonPressedAtStartIsIgnored() {
  const auto first = sample(500, true);  // still held from the click that powered the board on
  CHECK(!first.pressStarted && !first.down);
  CHECK(!sample(900, false).clicked);
  CHECK(sample(1000, true).pressStarted);
}

void powerButtonWrapsClock() {
  const unsigned long nearWrap = static_cast<unsigned long>(-100);
  sample(nearWrap, false);
  CHECK(sample(nearWrap + 60, true).pressStarted);
  CHECK(sample(nearWrap + 120, false).clicked);  // wrapped past zero
}

void powerButtonOnBrokenBus() {
  nackUntil = static_cast<unsigned long>(-1);
  const auto events = board::pollPowerButton(5000);
  CHECK(!events.clicked && !events.pressStarted && !events.holdReached && !events.down);
}

// The double-click power-off switch is a convenience. If it cannot be set, the board
// must still come up: the panel supply and the charger matter more.
void doubleClickPowerOffFailureIsNotFatal() {
  regs[pm1::REG_WAKE_SRC] = 0x20;
  regs[pm1::REG_BTN_CFG_2] = 0xFE;
  stuckWriteReg = pm1::REG_BTN_CFG_2;  // the PM1 accepts the write but the bit never sticks
  CHECK(board::ensureBooted());
  CHECK((regs[pm1::REG_BTN_CFG_2] & pm1::BTN_DOUBLE_OFF_DISABLE) == 0);
  CHECK((regs[pm1::REG_PWR_CFG] & pm1::CHG_EN) != 0);  // charging still enabled
  CHECK(board::setEpdPower(true));                     // and the panel can be powered
  CHECK((regs[pm1::REG_GPIO_OUT] & GPIO2) != 0);
}

// A write that failed at boot is tried again later, so one bad transaction does not leave
// the PM1's double-click power-off on for the whole session.
void doubleClickPowerOffIsRetried() {
  regs[pm1::REG_BTN_CFG_2] = 0xFE;
  stuckWriteReg = pm1::REG_BTN_CFG_2;
  CHECK(board::ensureBooted());
  CHECK((regs[pm1::REG_BTN_CFG_2] & pm1::BTN_DOUBLE_OFF_DISABLE) == 0);

  stuckWriteReg = -1;                        // the bus recovers
  board::pollPowerButton(hostMillis + 100);  // too soon after the failed try: nothing happens
  CHECK((regs[pm1::REG_BTN_CFG_2] & pm1::BTN_DOUBLE_OFF_DISABLE) == 0);
  hostMillis += board::BOOT_RETRY_MS + 100;
  board::pollPowerButton(hostMillis);
  CHECK(regs[pm1::REG_BTN_CFG_2] == 0xFF);

  // Once it worked it is not written again, even if something else changed the register.
  regs[pm1::REG_BTN_CFG_2] = 0x00;
  hostMillis += 5000;
  board::pollPowerButton(hostMillis);
  CHECK(regs[pm1::REG_BTN_CFG_2] == 0x00);
}

void doubleClickPowerOffIsDisabledWhenTheWriteWorks() {
  regs[pm1::REG_BTN_CFG_2] = 0xFE;  // other bits must survive
  CHECK(board::ensureBooted());
  CHECK(regs[pm1::REG_BTN_CFG_2] == 0xFF);
}

void powerButtonLevel() {
  bool pressed = false;
  regs[pm1::REG_BTN_STATUS] = 0;
  CHECK(board::readPowerButtonPressed(&pressed) && !pressed);
  regs[pm1::REG_BTN_STATUS] = pm1::BTN_PRESSED;
  CHECK(board::readPowerButtonPressed(&pressed) && pressed);
  // A pending click event on top of a held level still reads as held.
  regs[pm1::REG_BTN_STATUS] = pm1::BTN_PRESSED | pm1::BTN_EVENT;
  CHECK(board::readPowerButtonPressed(&pressed) && pressed);
  // An event with the key already released reads as released.
  regs[pm1::REG_BTN_STATUS] = pm1::BTN_EVENT;
  CHECK(board::readPowerButtonPressed(&pressed) && !pressed);
  CHECK(!board::readPowerButtonPressed(nullptr));

  // A bus error is "unknown", never "released".
  pressed = true;
  failReadsOfReg = pm1::REG_BTN_STATUS;
  CHECK(!board::readPowerButtonPressed(&pressed));
  CHECK(pressed);
}

void statusLed() {
  regs[pm1::REG_PWR_CFG] = 0x0F;  // charger, DCDC, LDO and boost on
  CHECK(board::setStatusLed(true));
  CHECK((regs[pm1::REG_PWR_CFG] & pm1::LED_EN) != 0);
  CHECK((regs[pm1::REG_PWR_CFG] & 0x0F) == 0x0F);  // other rails untouched
  CHECK(board::setStatusLed(false));
  CHECK((regs[pm1::REG_PWR_CFG] & pm1::LED_EN) == 0);
  CHECK((regs[pm1::REG_PWR_CFG] & 0x0F) == 0x0F);
}

void statusLedOnBrokenBus() {
  nackUntil = static_cast<unsigned long>(-1);
  CHECK(!board::setStatusLed(true));
}
}  // namespace

int main(int argc, char** argv) {
  if (argc != 2) {
    (void)std::fprintf(stderr, "usage: %s <scenario>\n", argv[0]);
    return 2;
  }
  const char* scenario = argv[1];
  struct Entry {
    const char* name;
    void (*run)();
  };
  const Entry entries[] = {
      {"healthy", healthy},
      {"led-off-at-bring-up", ledIsOffAfterBringUp},
      {"snapshot-text", snapshotTextListsTheRegisters},
      {"snapshot-reads", snapshotReadsTheRealRegisters},
      {"snapshot-bus-failure", snapshotFailsWhenTheBusDoes},
      {"snapshot-schedule", snapshotIsPrintedAgainAfterTheMonitorAttaches},
      {"press-timer", pressTimerReportsTheHeldTime},
      {"press-timer-at-start", pressTimerIgnoresAPressAlreadyDownAtStart},
      {"epd-power", epdPower},
      {"lit-rail-stays-up", litRailStaysUp},
      {"retries-after-failure", retriesAfterFailure},
      {"button-config-failure", buttonConfigFailureDoesNotKeepThePanelDark},
      {"charge-enable-failure", chargeEnableFailureDoesNotKeepThePanelDark},
      {"charger-status-failure", chargerStatusSetupFailureDoesNotKeepThePanelDark},
      {"panel-supply-failure", panelSupplySetupFailureIsRetried},
      {"display-request-retries", displayRequestRetriesThePanelSupply},
      {"display-request-gives-up", displayRequestGivesUpAfterThreeAttempts},
      {"long-press-retried", longPressFailureIsRetried},
      {"wake-read-failure", wakeSourceReadFailureIsNotCleared},
      {"charging", charging},
      {"power-button", powerButton},
      {"power-button-clock-wrap", powerButtonWrapsClock},
      {"power-button-rate", powerButtonIsRateLimited},
      {"power-button-at-start", powerButtonPressedAtStartIsIgnored},
      {"power-button-broken-bus", powerButtonOnBrokenBus},
      {"double-off-not-fatal", doubleClickPowerOffFailureIsNotFatal},
      {"double-off-disabled", doubleClickPowerOffIsDisabledWhenTheWriteWorks},
      {"double-off-retried", doubleClickPowerOffIsRetried},
      {"power-button-level", powerButtonLevel},
      {"status-led", statusLed},
      {"status-led-broken-bus", statusLedOnBrokenBus},
  };
  for (const Entry& entry : entries) {
    if (!std::strcmp(scenario, entry.name)) {
      entry.run();
      (void)std::printf("ok: %s\n", entry.name);
      return 0;
    }
  }
  (void)std::fprintf(stderr, "unknown scenario: %s\n", scenario);
  return 2;
}
