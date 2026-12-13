#pragma once

// Turns power-button level samples into click and hold events.
//
// Pure logic: the caller supplies the time and the sampled level, and says
// whether the sample could be read. A press that is already down on the first
// sample (the click that turned the board on) is ignored until it is released.

#include "PressTimeline.h"

namespace freeink {

// How long the button is held to ask for sleep. The PM1's own long-press (download mode) must be
// longer: it is 2 s after a reset and the firmware moves it to 4 s (M5Pm1.h, BTN_LONG_4S).
constexpr unsigned long POWER_HOLD_MS = 3000;  // Source: owner spec R6 (SPEC-draft.md, hold about 3 s to sleep)

struct PowerButtonEvents {
  bool pressStarted = false;  // went down on this sample
  bool clicked = false;       // went up on this sample after a short press
  bool holdReached = false;   // crossed the hold mark while still down (fires once)
  bool down = false;          // held down right now
};

class PowerButtonTracker {
 public:
  PowerButtonTracker() noexcept = default;

  PowerButtonEvents update(unsigned long nowMs, bool down, bool sampleOk) {
    PowerButtonEvents events;
    if (!sampleOk) {
      events.down = timeline_.down();
      return events;
    }
    if (!seeded_) {
      seeded_ = true;
      ignoring_ = down;
    }
    if (ignoring_) {
      if (!down) ignoring_ = false;
      return events;
    }
    const PressEvents pressed = timeline_.update(nowMs, down);
    events.pressStarted = pressed.started;
    if (pressed.started) holdReported_ = false;
    // A press that was held long enough counts even if every read around the mark failed and the
    // first good read is the release: the owner asked for sleep. It is still reported only once.
    const bool heldLongEnoughAtRelease = pressed.released && pressed.kind != PressKind::Tap && !holdReported_;
    events.holdReached = pressed.holdReached || heldLongEnoughAtRelease;
    if (events.holdReached) holdReported_ = true;
    events.clicked = pressed.released && pressed.kind == PressKind::Tap;
    events.down = timeline_.down();
    return events;
  }

  bool down() const { return timeline_.down(); }

 private:
  PressTimeline timeline_{POWER_HOLD_MS, 0};
  bool seeded_ = false;
  bool ignoring_ = false;
  bool holdReported_ = false;
};

}  // namespace freeink
