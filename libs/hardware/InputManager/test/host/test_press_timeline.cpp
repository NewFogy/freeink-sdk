// PressTimeline turns a stream of (time, key down) samples into tap, hold and
// long-hold events. It is pure logic: no hardware, no clock of its own.
#include <PressTimeline.h>

#include <cstdio>
#include <cstdlib>

#define CHECK(cond)                                                                       \
  do {                                                                                    \
    if (!(cond)) {                                                                        \
      (void)std::fprintf(stderr, "%s:%d: check failed: %s\n", __FILE__, __LINE__, #cond); \
      std::abort();                                                                       \
    }                                                                                     \
  } while (0)

using freeink::PressEvents;
using freeink::PressKind;
using freeink::PressTimeline;

namespace {
constexpr unsigned long HOLD = 700;
constexpr unsigned long LONG = 1700;

bool quiet(const PressEvents& e) {
  return !e.started && !e.holdReached && !e.longReached && !e.released && e.kind == PressKind::None;
}

void idleStaysQuiet() {
  PressTimeline t(HOLD, LONG);
  for (unsigned long now = 0; now < 5000; now += 50) CHECK(quiet(t.update(now, false)));
  CHECK(!t.down());
}

void shortPressIsATap() {
  PressTimeline t(HOLD, LONG);
  CHECK(t.update(0, false).started == false);
  const PressEvents start = t.update(100, true);
  CHECK(start.started && !start.released);
  CHECK(t.down());
  CHECK(quiet(t.update(200, true)));
  const PressEvents end = t.update(300, false);
  CHECK(end.released && end.kind == PressKind::Tap && end.heldMs == 200);
  CHECK(!t.down());
}

void holdMarkFiresOnceAndReleaseIsAHold() {
  PressTimeline t(HOLD, LONG);
  t.update(0, true);
  CHECK(!t.update(699, true).holdReached);
  CHECK(t.update(700, true).holdReached);  // exactly at the mark
  CHECK(!t.update(800, true).holdReached);
  CHECK(!t.update(1000, true).holdReached);
  const PressEvents end = t.update(1200, false);
  CHECK(end.released && end.kind == PressKind::Hold && end.heldMs == 1200);
}

void longMarkFiresOnceAndReleaseIsLong() {
  PressTimeline t(HOLD, LONG);
  t.update(0, true);
  CHECK(t.update(700, true).holdReached);
  CHECK(!t.update(1699, true).longReached);
  CHECK(t.update(1700, true).longReached);
  CHECK(!t.update(1800, true).longReached);
  const PressEvents end = t.update(2500, false);
  CHECK(end.kind == PressKind::Long && end.heldMs == 2500);
}

void aSlowPollCanCrossBothMarksAtOnce() {
  PressTimeline t(HOLD, LONG);
  t.update(0, true);
  const PressEvents e = t.update(3000, true);  // the loop stalled for 3 s
  CHECK(e.holdReached && e.longReached);
  CHECK(quiet(t.update(3100, true)));
}

void noLongMarkMeansHoldIsTheTop() {
  PressTimeline t(HOLD, 0);  // 0 = no long mark
  t.update(0, true);
  CHECK(t.update(700, true).holdReached);
  CHECK(!t.update(60000, true).longReached);
  CHECK(t.update(61000, false).kind == PressKind::Hold);
}

void everyPressStartsFresh() {
  PressTimeline t(HOLD, LONG);
  t.update(0, true);
  t.update(900, true);
  CHECK(t.update(1000, false).kind == PressKind::Hold);
  const PressEvents again = t.update(1100, true);
  CHECK(again.started && !again.holdReached);
  CHECK(!t.update(1600, true).holdReached);  // 500 ms into the second press
  CHECK(t.update(1800, true).holdReached);   // 700 ms into the second press
  CHECK(t.update(1900, false).kind == PressKind::Hold);
}

void aKeyAlreadyDownOnFirstSampleCountsFromThatSample() {
  PressTimeline t(HOLD, LONG);
  const PressEvents first = t.update(5000, true);
  CHECK(first.started);
  CHECK(!t.update(5600, true).holdReached);
  CHECK(t.update(5700, true).holdReached);
}

void worksAcrossTheMillisWrap() {
  constexpr unsigned long NEAR_WRAP = static_cast<unsigned long>(-300);
  PressTimeline t(HOLD, LONG);
  t.update(NEAR_WRAP, true);
  CHECK(!t.update(NEAR_WRAP + 200, true).holdReached);
  CHECK(t.update(NEAR_WRAP + 700, true).holdReached);  // this sum wraps past zero
  const PressEvents end = t.update(NEAR_WRAP + 800, false);
  CHECK(end.heldMs == 800 && end.kind == PressKind::Hold);
}

void releaseWithoutPressIsIgnored() {
  PressTimeline t(HOLD, LONG);
  CHECK(quiet(t.update(10, false)));
  CHECK(quiet(t.update(20, false)));
}
}  // namespace

int main() {
  idleStaysQuiet();
  shortPressIsATap();
  holdMarkFiresOnceAndReleaseIsAHold();
  longMarkFiresOnceAndReleaseIsLong();
  aSlowPollCanCrossBothMarksAtOnce();
  noLongMarkMeansHoldIsTheTop();
  everyPressStartsFresh();
  aKeyAlreadyDownOnFirstSampleCountsFromThatSample();
  worksAcrossTheMillisWrap();
  releaseWithoutPressIsIgnored();
  std::puts("press timeline: all checks passed");
  return 0;
}
