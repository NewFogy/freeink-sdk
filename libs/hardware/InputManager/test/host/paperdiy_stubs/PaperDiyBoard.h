#pragma once

// Test double for the PM1 bring-up: records calls and lets a test hold the power button.
// The click and hold logic is the real tracker; only the PM1 read is faked.
#include <PowerButtonTracker.h>

namespace freeink::paperdiy {
inline bool powerButtonLevel = false;  // true = the power button is held down
inline int bootCalls = 0;
inline int pollCalls = 0;
inline unsigned long lastPollMs = 0;

inline bool ensureBooted() {
  ++bootCalls;
  return true;
}

inline PowerButtonTracker tracker;

// A new test starts with the board freshly powered: no press in progress.
inline void resetPowerButton() {
  tracker = PowerButtonTracker();
  powerButtonLevel = false;
}

inline PowerButtonEvents pollPowerButton(unsigned long nowMs) {
  ++pollCalls;
  lastPollMs = nowMs;
  return tracker.update(nowMs, powerButtonLevel, true);
}
}  // namespace freeink::paperdiy
