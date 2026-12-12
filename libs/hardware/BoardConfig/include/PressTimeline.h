#pragma once

// Turns (time, key down) samples into tap, hold and long-hold events.
//
// Pure logic: the caller supplies the time, so it runs the same on the device
// and in host tests. Times use unsigned subtraction and survive the millis()
// wrap. A mark of 0 is disabled.

#include <cstdint>

namespace freeink {

enum class PressKind : uint8_t { None, Tap, Hold, Long };

struct PressEvents {
  bool started = false;              // the key went down on this sample
  bool holdReached = false;          // crossed the hold mark while still down (fires once)
  bool longReached = false;          // crossed the long mark while still down (fires once)
  bool released = false;             // the key went up on this sample
  PressKind kind = PressKind::None;  // how the press ended; set with `released`
  unsigned long heldMs = 0;          // how long it was down; set with `released`
};

class PressTimeline {
 public:
  constexpr PressTimeline(unsigned long holdMs, unsigned long longMs) noexcept : holdMs_(holdMs), longMs_(longMs) {}

  PressEvents update(unsigned long nowMs, bool down) {
    PressEvents events;
    if (down && !down_) {
      down_ = true;
      holdSeen_ = false;
      longSeen_ = false;
      startMs_ = nowMs;
      events.started = true;
      return events;
    }
    if (!down && down_) {
      down_ = false;
      const unsigned long held = nowMs - startMs_;
      events.released = true;
      events.heldMs = held;
      events.kind = classify(held);
      return events;
    }
    if (down_) {
      const unsigned long held = nowMs - startMs_;
      if (!holdSeen_ && holdMs_ != 0 && held >= holdMs_) {
        holdSeen_ = true;
        events.holdReached = true;
      }
      if (!longSeen_ && longMs_ != 0 && held >= longMs_) {
        longSeen_ = true;
        events.longReached = true;
      }
    }
    return events;
  }

  bool down() const { return down_; }

 private:
  PressKind classify(unsigned long held) const {
    if (longMs_ != 0 && held >= longMs_) return PressKind::Long;
    if (holdMs_ != 0 && held >= holdMs_) return PressKind::Hold;
    return PressKind::Tap;
  }

  unsigned long holdMs_;
  unsigned long longMs_;
  unsigned long startMs_ = 0;
  bool down_ = false;
  bool holdSeen_ = false;
  bool longSeen_ = false;
};

}  // namespace freeink
