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
constexpr int KEY_A = 4;  // up, short press = previous page
constexpr int KEY_B = 3;  // down, short press = next page

// sides: bit 0 = key A held, bit 1 = key B held. Keys are active low.
void tick(InputManager& input, unsigned long now, unsigned sides, bool click = false) {
  fakeNow = now;
  gpioLevels[KEY_A] = sides & 1 ? LOW : HIGH;
  gpioLevels[KEY_B] = sides & 2 ? LOW : HIGH;
  freeink::paperdiy::powerButtonClicked = click;
  input.update();
}

void profile() {
  const auto& active = BoardConfig::ACTIVE;
  CHECK(active.board == BoardConfig::Board::PaperDiy);
  CHECK(BoardConfig::isPaperDiy());
  CHECK(active.inputStyle == BoardConfig::InputStyle::DigitalTwoButton);
  CHECK(active.input.up == KEY_A && active.input.down == KEY_B);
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

void pmicClickIsAOneTickPowerPress() {
  InputManager input;
  tick(input, 0, 0);
  tick(input, 100, 0, true);
  CHECK(input.wasPressed(InputManager::BTN_POWER));
  CHECK(input.getPowerButtonHeldTime() == 0);  // a pulse has no hold duration
  fakeNow = 700;
  CHECK(input.getPowerButtonHeldTime() == 0);
  tick(input, 700, 0);
  CHECK(input.wasReleased(InputManager::BTN_POWER));
  CHECK(!input.isPressed(InputManager::BTN_POWER));
  tick(input, 701, 0);
  CHECK(!input.wasReleased(InputManager::BTN_POWER));
}

void pmicClickDuringAKeyHoldDoesNotBecomeAHold() {
  InputManager input;
  tick(input, 0, 1);
  tick(input, 1000, 1, true);  // the click arrives long after key A went down
  CHECK(input.wasPressed(InputManager::BTN_POWER));
  CHECK(input.getPowerButtonHeldTime() == 0);
  CHECK(input.isPressed(InputManager::BTN_BACK));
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
  longPressesAreBackAndConfirm();
  bothKeysHeldIsPower();
  pmicClickIsAOneTickPowerPress();
  pmicClickDuringAKeyHoldDoesNotBecomeAHold();
  everyUpdatePollsThePmic();
  std::puts("PaperDIY two-key input and PMIC power button passed");
  return 0;
}
