// KeyDebounce: a level counts only after it has been steady for DEBOUNCE_MS.
#include <cstdio>
#include <cstdlib>

#include "KeyDebounce.h"

#define CHECK(cond)                                                                       \
  do {                                                                                    \
    if (!(cond)) {                                                                        \
      (void)std::fprintf(stderr, "%s:%d: check failed: %s\n", __FILE__, __LINE__, #cond); \
      std::abort();                                                                       \
    }                                                                                     \
  } while (0)

using freeink::KeyDebounce;

namespace {
constexpr unsigned long D = freeink::KEY_DEBOUNCE_MS;

void theFirstSampleIsTrustedAtOnce() {
  KeyDebounce released;
  CHECK(!released.update(0, false));
  KeyDebounce heldAtStart;
  CHECK(heldAtStart.update(0, true));  // a key already down when the device starts is down, not "bouncing"
}

void aPressCountsOnlyAfterItIsSteady() {
  KeyDebounce k;
  k.update(0, false);
  CHECK(!k.update(100, true));  // first sight of the new level
  CHECK(!k.update(100 + D - 1, true));
  CHECK(k.update(100 + D, true));  // steady for the whole window
  CHECK(k.update(100 + D + 500, true));
}

void aReleaseNeedsTheSameSteadyTime() {
  KeyDebounce k;
  k.update(0, true);
  CHECK(k.update(100, false));
  CHECK(k.update(100 + D - 1, false));
  CHECK(!k.update(100 + D, false));
}

void aBounceNeverGetsThrough() {
  KeyDebounce k;
  k.update(0, false);
  // down, up, down, up inside the window: the stable level never changes.
  CHECK(!k.update(100, true));
  CHECK(!k.update(103, false));
  CHECK(!k.update(106, true));
  CHECK(!k.update(109, false));
  CHECK(!k.update(109 + D + 5, false));
}

void aBounceThatSettlesDownIsCountedFromTheLastChange() {
  KeyDebounce k;
  k.update(0, false);
  k.update(100, true);
  k.update(104, false);
  k.update(108, true);  // the last change: the window restarts here
  CHECK(!k.update(108 + D - 1, true));
  CHECK(k.update(108 + D, true));
}

void aSampleGapLongerThanTheWindowStillNeedsTwoLooks() {
  // The main loop can be slow. One sample of a new level is not proof, whatever the gap before it.
  KeyDebounce k;
  k.update(0, false);
  CHECK(!k.update(5000, true));
  CHECK(k.update(5000 + D, true));
}

void worksAcrossTheMillisWrap() {
  const unsigned long nearWrap = static_cast<unsigned long>(-5);
  KeyDebounce k;
  k.update(nearWrap - 100, false);
  CHECK(!k.update(nearWrap, true));
  CHECK(k.update(nearWrap + D, true));  // wraps past zero
}
}  // namespace

int main() {
  theFirstSampleIsTrustedAtOnce();
  aPressCountsOnlyAfterItIsSteady();
  aReleaseNeedsTheSameSteadyTime();
  aBounceNeverGetsThrough();
  aBounceThatSettlesDownIsCountedFromTheLastChange();
  aSampleGapLongerThanTheWindowStillNeedsTwoLooks();
  worksAcrossTheMillisWrap();
  std::puts("key debounce: all checks passed");
  return 0;
}
