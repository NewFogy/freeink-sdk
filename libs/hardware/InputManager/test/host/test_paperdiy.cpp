// PaperDIY input: two side keys on GPIO4/GPIO3 plus a PM1 power button, no touch.
#include <InputManager.h>
#include <PaperDiyBoard.h>

#include <cstdio>
#include <cstdlib>

#define CHECK(cond)                                                                       \
  do {                                                                                    \
    if (!(cond)) {                                                                        \
      (void)std::fprintf(stderr, "%s:%d: check failed: %s\n", __FILE__, __LINE__, #cond); \
      std::abort();                                                                       \
    }                                                                                     \
  } while (0)

namespace {
// The profile decides which GPIO is "up" (turned with the screen), so the tests follow it.
const auto KEY_A = BoardConfig::ACTIVE.input.up;    // short press = previous page
const auto KEY_B = BoardConfig::ACTIVE.input.down;  // short press = next page

// sides: bit 0 = key A held, bit 1 = key B held. Keys are active low.
void tick(InputManager& input, unsigned long now, unsigned sides, bool powerDown = false) {
  fakeNow = now;
  gpioLevels[KEY_A] = sides & 1 ? LOW : HIGH;
  gpioLevels[KEY_B] = sides & 2 ? LOW : HIGH;
  freeink::paperdiy::powerButtonLevel = powerDown;
  input.update();
}

void profile() {
  const auto& active = BoardConfig::ACTIVE;
  CHECK(active.board == BoardConfig::Board::PaperDiy);
  CHECK(BoardConfig::isPaperDiy());
  CHECK(active.inputStyle == BoardConfig::InputStyle::DigitalTwoButton);
  CHECK(active.input.up == KEY_A && active.input.down == KEY_B);
  CHECK((KEY_A == 3 && KEY_B == 4) || (KEY_A == 4 && KEY_B == 3));
  CHECK(active.input.back < 0 && active.input.confirm < 0 && active.input.left < 0 && active.input.right < 0);
  CHECK(active.touch.controller == BoardConfig::TouchController::None);
  CHECK(!active.input.powerActiveHigh);
}

void beginTakesOverThePowerButton() {
  freeink::paperdiy::bootCalls = 0;
  InputManager input;
  input.begin();
  CHECK(freeink::paperdiy::bootCalls == 1);
}

void shortPressesPage() {
  for (unsigned side : {1u, 2u}) {
    InputManager input;
    tick(input, 0, 0);
    tick(input, 100, side);
    CHECK(!input.wasPressed(InputManager::BTN_UP) && !input.wasPressed(InputManager::BTN_DOWN));
    tick(input, 200, 0);  // a page turn fires on release
    const auto logical = side == 1 ? InputManager::BTN_UP : InputManager::BTN_DOWN;
    CHECK(input.wasPressed(logical));
    CHECK(input.wasReleased(logical));
    tick(input, 300, 0);
    CHECK(!input.wasAnyPressed());
  }
}

// Contact bounce right after a press must not read as a quick release and a second press.
void contactBounceIsOnePageTurn() {
  for (unsigned side : {1u, 2u}) {
    InputManager input;
    tick(input, 0, 0);
    tick(input, 100, side);
    tick(input, 103, 0);  // bounce
    CHECK(!input.wasAnyPressed());
    tick(input, 106, side);
    CHECK(!input.wasAnyPressed());
    tick(input, 200, side);
    CHECK(!input.wasAnyPressed());
    tick(input, 300, 0);  // the real release
    const auto logical = side == 1 ? InputManager::BTN_UP : InputManager::BTN_DOWN;
    CHECK(input.wasPressed(logical));
    tick(input, 400, 0);
    CHECK(!input.wasAnyPressed());
  }
}

void longPressesAreBackAndConfirm() {
  for (unsigned side : {1u, 2u}) {
    InputManager input;
    tick(input, 0, 0);
    tick(input, 100, side);
    tick(input, 100 + 649, side);
    CHECK(!input.wasAnyPressed());  // one millisecond short of the hold threshold
    tick(input, 100 + 650, side);
    const auto logical = side == 1 ? InputManager::BTN_BACK : InputManager::BTN_CONFIRM;
    CHECK(input.wasPressed(logical));
    tick(input, 1200, 0);
    CHECK(input.wasReleased(logical));
    CHECK(!input.wasPressed(InputManager::BTN_UP) && !input.wasPressed(InputManager::BTN_DOWN));
  }
}

void bothKeysHeldIsPower() {
  InputManager input;
  tick(input, 0, 0);
  tick(input, 100, 3);
  tick(input, 100 + 650, 3);
  CHECK(input.wasPressed(InputManager::BTN_POWER));
  CHECK(input.getPowerButtonHeldTime() == 650);
  tick(input, 1200, 0);
  CHECK(input.wasReleased(InputManager::BTN_POWER));
  // Releasing the chord is not a page turn.
  CHECK(!input.wasPressed(InputManager::BTN_UP) && !input.wasPressed(InputManager::BTN_DOWN));
}

void powerClickIsAOneTickPowerPress() {
  freeink::paperdiy::resetPowerButton();
  InputManager input;
  tick(input, 0, 0);
  tick(input, 100, 0, true);
  CHECK(!input.wasPressed(InputManager::BTN_POWER));  // a click is known only on release
  CHECK(input.isPowerButtonDown());
  tick(input, 200, 0, false);
  CHECK(input.wasPressed(InputManager::BTN_POWER));
  CHECK(input.getPowerButtonHeldTime() == 0);  // a pulse has no hold duration
  CHECK(!input.isPowerButtonDown());
  tick(input, 300, 0);
  CHECK(input.wasReleased(InputManager::BTN_POWER));
  CHECK(!input.isPressed(InputManager::BTN_POWER));
  tick(input, 301, 0);
  CHECK(!input.wasReleased(InputManager::BTN_POWER));
}

void powerClickDuringAKeyHoldDoesNotBecomeAHold() {
  freeink::paperdiy::resetPowerButton();
  InputManager input;
  tick(input, 0, 1);
  tick(input, 1000, 1, true);
  tick(input, 1100, 1, false);  // the click arrives long after key A went down
  CHECK(input.wasPressed(InputManager::BTN_POWER));
  CHECK(input.getPowerButtonHeldTime() == 0);
  CHECK(input.isPressed(InputManager::BTN_BACK));
}

void powerHoldIsReportedOnceAndIsNotAClick() {
  freeink::paperdiy::resetPowerButton();
  InputManager input;
  tick(input, 0, 0);
  tick(input, 100, 0, true);
  CHECK(!input.takePowerHoldReached());
  tick(input, 100 + freeink::POWER_HOLD_MS - 1, 0, true);
  CHECK(!input.takePowerHoldReached());
  tick(input, 100 + freeink::POWER_HOLD_MS, 0, true);
  CHECK(input.isPowerButtonDown());
  CHECK(input.takePowerHoldReached());
  CHECK(!input.takePowerHoldReached());  // taken once
  tick(input, 100 + freeink::POWER_HOLD_MS + 500, 0, false);
  CHECK(!input.wasPressed(InputManager::BTN_POWER));  // letting go after a hold is not a click
  CHECK(!input.isPowerButtonDown());
}

void aPowerPressHeldFromBootIsIgnored() {
  freeink::paperdiy::resetPowerButton();
  InputManager input;
  tick(input, 0, 0, true);  // still down from the click that turned the board on
  CHECK(!input.isPowerButtonDown());
  tick(input, 3500, 0, true);
  CHECK(!input.takePowerHoldReached());
  tick(input, 3600, 0, false);
  CHECK(!input.wasPressed(InputManager::BTN_POWER));
}

void sideKeyFeedbackMarksAPress() {
  InputManager input;
  tick(input, 0, 0);
  CHECK(!input.takeSideKeyFeedback().pressStarted);
  tick(input, 100, 1);
  auto fb = input.takeSideKeyFeedback();
  CHECK(fb.pressStarted && !fb.holdReached && !fb.longReached);
  CHECK(!input.takeSideKeyFeedback().pressStarted);  // consumed
  tick(input, 100 + 649, 1);
  CHECK(!input.takeSideKeyFeedback().holdReached);
  tick(input, 100 + 650, 1);
  fb = input.takeSideKeyFeedback();
  CHECK(fb.holdReached && !fb.longReached);
  tick(input, 100 + 1649, 1);
  CHECK(!input.takeSideKeyFeedback().longReached);
  tick(input, 100 + 1650, 1);  // the activities' Home hold counts from the 650 ms Back edge
  fb = input.takeSideKeyFeedback();
  CHECK(fb.longReached && !fb.holdReached);
}

void sideKeyFeedbackKeepsMarksUntilTaken() {
  InputManager input;
  tick(input, 0, 0);
  tick(input, 100, 2);
  tick(input, 100 + 650, 2);
  tick(input, 100 + 1650, 2);  // two marks pass before the caller looks
  const auto fb = input.takeSideKeyFeedback();
  CHECK(fb.pressStarted && fb.holdReached && fb.longReached);
}

void sideKeyFeedbackIgnoresAReleasedKey() {
  InputManager input;
  tick(input, 0, 0);
  tick(input, 100, 1);
  tick(input, 300, 0);  // a tap
  input.takeSideKeyFeedback();
  tick(input, 2000, 0);
  const auto fb = input.takeSideKeyFeedback();
  CHECK(!fb.pressStarted && !fb.holdReached && !fb.longReached);
}

// The owner can swap the two keys at run time (the screen was turned, or the keys are
// wired the other way round than guessed). The swap trades which GPIO is "up".
void swappedKeysTradePlaces() {
  for (unsigned side : {1u, 2u}) {
    InputManager input;
    input.setKeysSwapped(true);
    tick(input, 0, 0);
    tick(input, 100, side);
    tick(input, 200, 0);                                                             // a tap, released
    const auto logical = side == 1 ? InputManager::BTN_DOWN : InputManager::BTN_UP;  // traded
    CHECK(input.wasPressed(logical));
    const auto other = side == 1 ? InputManager::BTN_UP : InputManager::BTN_DOWN;
    CHECK(!input.wasPressed(other));
  }
}

void swappedKeysKeepTheirHolds() {
  InputManager input;
  input.setKeysSwapped(true);
  tick(input, 0, 0);
  tick(input, 100, 1);  // the GPIO that is "up" unswapped is now the lower key
  tick(input, 100 + 650, 1);
  CHECK(input.wasPressed(InputManager::BTN_CONFIRM));  // a hold of the lower key is Confirm
  tick(input, 1200, 0);
  CHECK(input.wasReleased(InputManager::BTN_CONFIRM));
}

void swappingBackRestoresTheProfile() {
  InputManager input;
  input.setKeysSwapped(true);
  input.setKeysSwapped(false);
  tick(input, 0, 0);
  tick(input, 100, 1);
  tick(input, 200, 0);
  CHECK(input.wasPressed(InputManager::BTN_UP));
}

void sideFeedbackFollowsTheSwapToo() {
  // Feedback is about physical presses, so a swap changes nothing there.
  InputManager input;
  input.setKeysSwapped(true);
  tick(input, 0, 0);
  tick(input, 100, 2);
  CHECK(input.takeSideKeyFeedback().pressStarted);
}

void everyUpdatePollsThePmic() {
  freeink::paperdiy::pollCalls = 0;
  InputManager input;
  for (unsigned long now = 0; now < 5; ++now) tick(input, now * 10, 0);
  CHECK(freeink::paperdiy::pollCalls == 5);  // rate limiting is the board's job
  CHECK(freeink::paperdiy::lastPollMs == 40);
}
}  // namespace

int main() {
  profile();
  beginTakesOverThePowerButton();
  shortPressesPage();
  contactBounceIsOnePageTurn();
  longPressesAreBackAndConfirm();
  bothKeysHeldIsPower();
  powerClickIsAOneTickPowerPress();
  powerClickDuringAKeyHoldDoesNotBecomeAHold();
  powerHoldIsReportedOnceAndIsNotAClick();
  aPowerPressHeldFromBootIsIgnored();
  sideKeyFeedbackMarksAPress();
  sideKeyFeedbackKeepsMarksUntilTaken();
  sideKeyFeedbackIgnoresAReleasedKey();
  swappedKeysTradePlaces();
  swappedKeysKeepTheirHolds();
  swappingBackRestoresTheProfile();
  sideFeedbackFollowsTheSwapToo();
  everyUpdatePollsThePmic();
  std::puts("PaperDIY two-key input and PMIC power button passed");
  return 0;
}
