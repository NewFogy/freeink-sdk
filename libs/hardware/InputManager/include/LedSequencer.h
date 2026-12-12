#pragma once

// Decides what a single on/off LED should do at a given time.
//
// Pure logic: the caller supplies the time and writes the returned level to the
// pin. One-shot patterns play over a steady "held" level and then fall back to it.
// Elapsed time uses unsigned subtraction, so it survives the millis() wrap.

#include <cstddef>
#include <cstdint>

namespace freeink {

enum class LedPattern : uint8_t {
  None,
  Flash,        // one short pulse: a key was accepted
  DoubleFlash,  // two pulses: a key was refused
  Tick,         // a very short pulse: a hold mark was crossed
  Notch,        // a short dark gap: a hold mark was crossed while the LED is held on
};

class LedSequencer {
 public:
  void play(LedPattern pattern, unsigned long nowMs) {
    pattern_ = pattern;
    startMs_ = nowMs;
  }

  void cancel() { pattern_ = LedPattern::None; }

  void setHeld(bool held) { held_ = held; }

  bool level(unsigned long nowMs) const {
    bool shot = false;
    if (playing(nowMs, &shot)) return shot;
    return held_;
  }

  bool busy(unsigned long nowMs) const {
    bool ignored = false;
    return playing(nowMs, &ignored);
  }

 private:
  struct Segment {
    bool on;
    unsigned long durationMs;
  };

  static constexpr Segment FLASH[] = {{true, 80}};
  static constexpr Segment DOUBLE_FLASH[] = {{true, 80}, {false, 120}, {true, 80}};
  static constexpr Segment TICK[] = {{true, 60}};
  static constexpr Segment NOTCH[] = {{false, 150}};

  // True while a one-shot is running; `level` then holds what it asks for.
  bool playing(unsigned long nowMs, bool* level) const {
    const Segment* segments = nullptr;
    size_t count = 0;
    switch (pattern_) {
      case LedPattern::Flash:
        segments = FLASH;
        count = sizeof(FLASH) / sizeof(FLASH[0]);
        break;
      case LedPattern::DoubleFlash:
        segments = DOUBLE_FLASH;
        count = sizeof(DOUBLE_FLASH) / sizeof(DOUBLE_FLASH[0]);
        break;
      case LedPattern::Tick:
        segments = TICK;
        count = sizeof(TICK) / sizeof(TICK[0]);
        break;
      case LedPattern::Notch:
        segments = NOTCH;
        count = sizeof(NOTCH) / sizeof(NOTCH[0]);
        break;
      case LedPattern::None:
        return false;
    }
    unsigned long elapsed = nowMs - startMs_;
    // A clock that stepped back reads as a huge elapsed time; treat it as the start.
    if (static_cast<long>(elapsed) < 0) elapsed = 0;
    for (size_t i = 0; i < count; ++i) {
      if (elapsed < segments[i].durationMs) {
        *level = segments[i].on;
        return true;
      }
      elapsed -= segments[i].durationMs;
    }
    return false;
  }

  LedPattern pattern_ = LedPattern::None;
  unsigned long startMs_ = 0;
  bool held_ = false;
};

}  // namespace freeink
