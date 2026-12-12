#pragma once

// Decides what a single on/off LED should do at a given time.
//
// Pure logic: the caller supplies the time and writes the returned level to the
// pin. One-shot patterns play over a steady "held" level and then fall back to it.
// Elapsed time uses unsigned subtraction, so it survives the millis() wrap.

#include <array>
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

  static constexpr std::array<Segment, 1> FLASH = {{{true, 80}}};
  static constexpr std::array<Segment, 3> DOUBLE_FLASH = {{{true, 80}, {false, 120}, {true, 80}}};
  static constexpr std::array<Segment, 1> TICK = {{{true, 60}}};
  static constexpr std::array<Segment, 1> NOTCH = {{{false, 150}}};

  // Walks the segments of one pattern. True while elapsed time is still inside them.
  template <size_t N>
  static bool walk(const std::array<Segment, N>& segments, unsigned long elapsed, bool* level) {
    for (const Segment& segment : segments) {
      if (elapsed < segment.durationMs) {
        *level = segment.on;
        return true;
      }
      elapsed -= segment.durationMs;
    }
    return false;
  }

  // True while a one-shot is running; `level` then holds what it asks for.
  bool playing(unsigned long nowMs, bool* level) const {
    unsigned long elapsed = nowMs - startMs_;
    // A clock that stepped back reads as a huge elapsed time; treat it as the start.
    if (static_cast<long>(elapsed) < 0) elapsed = 0;
    switch (pattern_) {
      case LedPattern::Flash:
        return walk(FLASH, elapsed, level);
      case LedPattern::DoubleFlash:
        return walk(DOUBLE_FLASH, elapsed, level);
      case LedPattern::Tick:
        return walk(TICK, elapsed, level);
      case LedPattern::Notch:
        return walk(NOTCH, elapsed, level);
      case LedPattern::None:
        break;
    }
    return false;
  }

  LedPattern pattern_ = LedPattern::None;
  unsigned long startMs_ = 0;
  bool held_ = false;
};

}  // namespace freeink
