// KeyDebounce: a change is accepted at once, then ignored for KEY_DEBOUNCE_MS.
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

void aPressAndAReleaseAreSeenAtOnce() {
  KeyDebounce k;
  k.update(0, false);
  CHECK(k.update(100, true));
  CHECK(k.update(100 + D + 400, true));
  CHECK(!k.update(100 + D + 500, false));
}

void aShortTapSeenAtOnlyTwoSlowSamplesIsNotLost() {
  KeyDebounce k;
  k.update(0, false);
  CHECK(k.update(100, true));  // the loop only looked at 0, 100 and 200
  CHECK(!k.update(200, false));
}

void bounceAfterThePressIsIgnored() {
  KeyDebounce k;
  k.update(0, false);
  CHECK(k.update(100, true));
  CHECK(k.update(103, false));  // contact bounce
  CHECK(k.update(106, true));
  CHECK(k.update(109, false));
  CHECK(k.update(100 + D - 1, false));
  CHECK(!k.update(100 + D, false));  // the lockout is over and the key really is up
}

void bounceAfterTheReleaseIsIgnored() {
  KeyDebounce k;
  k.update(0, true);
  CHECK(!k.update(200, false));
  CHECK(!k.update(204, true));
  CHECK(!k.update(208, false));
  CHECK(k.update(200 + D, true));  // a real second press, after the lockout
}

void worksAcrossTheMillisWrap() {
  const unsigned long nearWrap = static_cast<unsigned long>(-5);
  KeyDebounce k;
  k.update(nearWrap - 100, false);
  CHECK(k.update(nearWrap, true));
  CHECK(k.update(nearWrap + D - 1, false));  // still locked out across the wrap
  CHECK(!k.update(nearWrap + D, false));
}
}  // namespace

int main() {
  theFirstSampleIsTrustedAtOnce();
  aPressAndAReleaseAreSeenAtOnce();
  aShortTapSeenAtOnlyTwoSlowSamplesIsNotLost();
  bounceAfterThePressIsIgnored();
  bounceAfterTheReleaseIsIgnored();
  worksAcrossTheMillisWrap();
  std::puts("key debounce: all checks passed");
  return 0;
}
