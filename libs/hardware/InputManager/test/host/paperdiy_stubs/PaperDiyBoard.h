#pragma once

// Test double for the PM1 bring-up: records calls and lets a test inject clicks.
namespace freeink::paperdiy {
inline bool powerButtonClicked = false;
inline int bootCalls = 0;
inline int pollCalls = 0;
inline unsigned long lastPollMs = 0;

inline bool ensureBooted() {
  ++bootCalls;
  return true;
}

inline bool pollPowerButtonClicked(unsigned long nowMs) {
  ++pollCalls;
  lastPollMs = nowMs;
  const bool clicked = powerButtonClicked;
  powerButtonClicked = false;
  return clicked;
}
}  // namespace freeink::paperdiy
