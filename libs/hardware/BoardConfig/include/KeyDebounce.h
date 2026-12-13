#pragma once

// Keeps contact bounce out of a key level. A change is accepted at once, then further changes are
// ignored for KEY_DEBOUNCE_MS, so the bounce that follows an edge is dropped. This is a lockout, not
// a "wait until steady" filter, on purpose: the main loop can sample slowly while a page is being
// prepared, and a filter that needs a second look would lose a short tap that the loop saw at only
// one sample. Pure logic: the caller supplies the time and the level. The first sample is trusted, so
// a key already down when the device starts is down.

namespace freeink {

// Source: M5PaperDIY-UserDemo main/hal/hal_button.cpp:18 (BUTTON_DEBOUNCE_MS = 10) at 71748ca.
// The demo waits for 10 ms of steady level; this lockout reuses its number, and the choice of a lockout is ours.
constexpr unsigned long KEY_DEBOUNCE_MS = 10;

class KeyDebounce {
 public:
  bool update(unsigned long nowMs, bool raw) {
    if (!seeded_) {
      seeded_ = true;
      stable_ = raw;
      return stable_;
    }
    if (raw != stable_ && (!changed_ || nowMs - lastChangeMs_ >= KEY_DEBOUNCE_MS)) {
      stable_ = raw;
      changed_ = true;
      lastChangeMs_ = nowMs;
    }
    return stable_;
  }

 private:
  bool seeded_ = false;
  bool changed_ = false;
  bool stable_ = false;
  unsigned long lastChangeMs_ = 0;
};

}  // namespace freeink
