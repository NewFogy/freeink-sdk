// PowerButtonTracker turns power-button level samples into click and hold events.
// Pure logic: the caller supplies the time and the sampled level.
#include <PowerButtonTracker.h>

#include <cstdio>
#include <cstdlib>

#define CHECK(cond)                                                                       \
  do {                                                                                    \
    if (!(cond)) {                                                                        \
      (void)std::fprintf(stderr, "%s:%d: check failed: %s\n", __FILE__, __LINE__, #cond); \
      std::abort();                                                                       \
    }                                                                                     \
  } while (0)

using freeink::PowerButtonEvents;
using freeink::PowerButtonTracker;

namespace {
constexpr unsigned long HOLD = freeink::POWER_HOLD_MS;

bool quiet(const PowerButtonEvents& e) { return !e.clicked && !e.holdReached && !e.pressStarted; }

void theHoldMarkIsAboutThreeSeconds() { CHECK(HOLD >= 2500 && HOLD <= 3500); }

void aQuickPressIsOneClickOnRelease() {
  PowerButtonTracker t;
  CHECK(quiet(t.update(0, false, true)));
  const PowerButtonEvents down = t.update(100, true, true);
  CHECK(down.pressStarted && !down.clicked && down.down);
  CHECK(quiet(t.update(200, true, true)));
  const PowerButtonEvents up = t.update(300, false, true);
  CHECK(up.clicked && !up.down);
  CHECK(quiet(t.update(400, false, true)));
}

void aLongPressSleepsOnceAndIsNotAClick() {
  PowerButtonTracker t;
  t.update(0, false, true);
  t.update(100, true, true);
  CHECK(!t.update(100 + HOLD - 1, true, true).holdReached);
  const PowerButtonEvents mark = t.update(100 + HOLD, true, true);
  CHECK(mark.holdReached && mark.down);
  CHECK(!t.update(100 + HOLD + 500, true, true).holdReached);
  const PowerButtonEvents up = t.update(100 + HOLD + 900, false, true);
  CHECK(!up.clicked);
}

void aPressAlreadyDownAtStartIsIgnored() {
  // The click that turned the board on may still be down when the firmware starts.
  PowerButtonTracker t;
  const PowerButtonEvents first = t.update(0, true, true);
  CHECK(quiet(first) && !first.down);
  CHECK(quiet(t.update(HOLD + 1000, true, true)));  // even a long one never fires
  const PowerButtonEvents up = t.update(HOLD + 2000, false, true);
  CHECK(!up.clicked);
  // The next press counts.
  CHECK(t.update(HOLD + 2100, true, true).pressStarted);
  CHECK(t.update(HOLD + 2200, false, true).clicked);
}

void twoPressesGiveTwoClicks() {
  PowerButtonTracker t;
  t.update(0, false, true);
  t.update(50, true, true);
  CHECK(t.update(120, false, true).clicked);
  t.update(200, true, true);
  CHECK(t.update(260, false, true).clicked);
}

void aFailedReadChangesNothing() {
  PowerButtonTracker t;
  t.update(0, false, true);
  t.update(100, true, true);
  CHECK(quiet(t.update(200, false, false)));  // the level is not trusted when the read failed
  CHECK(t.update(300, true, true).down);      // still the same press
  CHECK(t.update(400, false, true).clicked);
}

void aFailedReadDuringALongPressDoesNotLoseTheMark() {
  PowerButtonTracker t;
  t.update(0, false, true);
  t.update(100, true, true);
  CHECK(quiet(t.update(1000, true, false)));
  CHECK(t.update(100 + HOLD + 50, true, true).holdReached);
}

// If every read around the hold mark failed and the next good read already shows the button
// released, the owner still held it long enough to ask for sleep. Report it on that release.
void aHoldThatEndedInsideFailedReadsIsStillReported() {
  PowerButtonTracker t;
  t.update(0, false, true);
  t.update(100, true, true);
  CHECK(quiet(t.update(HOLD, true, false)));
  CHECK(quiet(t.update(HOLD + 400, true, false)));
  const PowerButtonEvents release = t.update(100 + HOLD + 600, false, true);
  CHECK(release.holdReached);
  CHECK(!release.clicked);
  CHECK(quiet(t.update(100 + HOLD + 700, false, true)));  // and only once
}

void aHoldReportedWhileDownIsNotReportedAgainOnRelease() {
  PowerButtonTracker t;
  t.update(0, false, true);
  t.update(100, true, true);
  CHECK(t.update(100 + HOLD, true, true).holdReached);
  const PowerButtonEvents release = t.update(100 + HOLD + 300, false, true);
  CHECK(!release.holdReached);
  CHECK(!release.clicked);
}

void aShortPressNeverReportsAHold() {
  PowerButtonTracker t;
  t.update(0, false, true);
  t.update(100, true, true);
  const PowerButtonEvents release = t.update(400, false, true);
  CHECK(release.clicked);
  CHECK(!release.holdReached);
}

void worksAcrossTheMillisWrap() {
  constexpr unsigned long NEAR_WRAP = static_cast<unsigned long>(-1000);
  PowerButtonTracker t;
  t.update(NEAR_WRAP, false, true);
  t.update(NEAR_WRAP + 100, true, true);
  CHECK(t.update(NEAR_WRAP + 100 + HOLD, true, true).holdReached);  // wraps past zero
}

void downFollowsTheButton() {
  PowerButtonTracker t;
  CHECK(!t.down());
  t.update(0, false, true);
  t.update(10, true, true);
  CHECK(t.down());
  t.update(20, false, true);
  CHECK(!t.down());
}
}  // namespace

int main() {
  theHoldMarkIsAboutThreeSeconds();
  aQuickPressIsOneClickOnRelease();
  aLongPressSleepsOnceAndIsNotAClick();
  aPressAlreadyDownAtStartIsIgnored();
  twoPressesGiveTwoClicks();
  aFailedReadChangesNothing();
  aFailedReadDuringALongPressDoesNotLoseTheMark();
  aHoldThatEndedInsideFailedReadsIsStillReported();
  aHoldReportedWhileDownIsNotReportedAgainOnRelease();
  aShortPressNeverReportsAHold();
  worksAcrossTheMillisWrap();
  downFollowsTheButton();
  std::puts("power button tracker: all checks passed");
  return 0;
}
