// LedSequencer decides what a single on/off LED should do at a given time.
// Pure logic: the caller supplies the time and applies the level to the pin.
#include <LedSequencer.h>

#include <cstdio>
#include <cstdlib>

#define CHECK(cond)                                                                       \
  do {                                                                                    \
    if (!(cond)) {                                                                        \
      (void)std::fprintf(stderr, "%s:%d: check failed: %s\n", __FILE__, __LINE__, #cond); \
      std::abort();                                                                       \
    }                                                                                     \
  } while (0)

using freeink::LedPattern;
using freeink::LedSequencer;

namespace {
void startsOffAndIdle() {
  LedSequencer led;
  CHECK(!led.level(0));
  CHECK(!led.level(123456));
  CHECK(!led.busy(0));
}

void flashIsOneShortPulse() {
  LedSequencer led;
  led.play(LedPattern::Flash, 1000);
  CHECK(led.level(1000));
  CHECK(led.level(1079));
  CHECK(!led.level(1080));
  CHECK(!led.level(1500));
  CHECK(led.busy(1079));
  CHECK(!led.busy(1080));
}

void doubleFlashIsTwoPulsesWithAGap() {
  LedSequencer led;
  led.play(LedPattern::DoubleFlash, 0);
  CHECK(led.level(0));
  CHECK(led.level(79));
  CHECK(!led.level(80));
  CHECK(!led.level(199));
  CHECK(led.level(200));
  CHECK(led.level(279));
  CHECK(!led.level(280));
  CHECK(!led.busy(280));
}

void tickIsShorterThanAFlash() {
  LedSequencer led;
  led.play(LedPattern::Tick, 0);
  CHECK(led.level(59));
  CHECK(!led.level(60));
}

void heldKeepsTheLedOn() {
  LedSequencer led;
  led.setHeld(true);
  CHECK(led.level(0));
  CHECK(led.level(60000));
  led.setHeld(false);
  CHECK(!led.level(60001));
}

void aNotchDarkensAHeldLedBriefly() {
  LedSequencer led;
  led.setHeld(true);
  led.play(LedPattern::Notch, 3000);
  CHECK(!led.level(3000));
  CHECK(!led.level(3149));
  CHECK(led.level(3150));  // back to held-on
  CHECK(led.level(9000));
}

void aFlashOverAHeldLedStaysOn() {
  LedSequencer led;
  led.setHeld(true);
  led.play(LedPattern::Flash, 0);
  CHECK(led.level(0));
  CHECK(led.level(500));
}

void playingAgainRestartsThePattern() {
  LedSequencer led;
  led.play(LedPattern::DoubleFlash, 0);
  CHECK(!led.level(100));
  led.play(LedPattern::Flash, 100);
  CHECK(led.level(100));
  CHECK(led.level(179));
  CHECK(!led.level(180));
}

void cancelStopsAPatternAtOnce() {
  LedSequencer led;
  led.play(LedPattern::DoubleFlash, 0);
  led.cancel();
  CHECK(!led.level(10));
  CHECK(!led.busy(10));
}

void timeBeforeTheStartIsTreatedAsTheStart() {
  LedSequencer led;
  led.play(LedPattern::Flash, 1000);
  CHECK(led.level(999));  // a clock that stepped back must not leave the LED stuck
}

void worksAcrossTheMillisWrap() {
  constexpr unsigned long NEAR_WRAP = static_cast<unsigned long>(-40);
  LedSequencer led;
  led.play(LedPattern::Flash, NEAR_WRAP);
  CHECK(led.level(NEAR_WRAP + 39));  // wraps past zero
  CHECK(!led.level(NEAR_WRAP + 80));
}
}  // namespace

int main() {
  startsOffAndIdle();
  flashIsOneShortPulse();
  doubleFlashIsTwoPulsesWithAGap();
  tickIsShorterThanAFlash();
  heldKeepsTheLedOn();
  aNotchDarkensAHeldLedBriefly();
  aFlashOverAHeldLedStaysOn();
  playingAgainRestartsThePattern();
  cancelStopsAPatternAtOnce();
  timeBeforeTheStartIsTreatedAsTheStart();
  worksAcrossTheMillisWrap();
  std::puts("led sequencer: all checks passed");
  return 0;
}
