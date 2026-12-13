#pragma once

// Text for the first-flash serial log. The PaperDIY facts still marked UNSOURCED (which register
// holds what, how long the power button is really held, what the chip reports) are settled by
// reading these numbers off a real board and writing them into the SDK notes. Pure formatting and
// timing, so it is tested on the host.

#include <cstddef>
#include <cstdint>
#include <cstdio>

namespace freeink {

struct Pm1Snapshot {
  uint8_t pwrSrc = 0;     // PWR_SRC (0x04): which supply powers the board
  uint8_t wakeSrc = 0;    // WAKE_SRC (0x05) as captured at boot, before it is cleared
  uint8_t pwrCfg = 0;     // PWR_CFG (0x06)
  uint8_t gpioIn = 0;     // GPIO_IN (0x12): input levels, charger status is bit 3
  uint8_t btnStatus = 0;  // BTN_Status (0x48)
  uint8_t btnCfg1 = 0;    // BTN_CFG (0x49)
  uint8_t btnCfg2 = 0;    // BTN_CFG_2 (0x4A)
};

// One line, cut to fit. Returns the length written (not counting the end mark).
inline int formatSnapshot(const Pm1Snapshot& s, char* out, size_t size) {
  if (!out || size == 0) return 0;
  const int written =
      std::snprintf(out, size,
                    "PM1 pwr_src=0x%02X wake=0x%02X pwr_cfg=0x%02X gpio_in=0x%02X btn_status=0x%02X btn_cfg1=0x%02X "
                    "btn_cfg2=0x%02X",
                    s.pwrSrc, s.wakeSrc, s.pwrCfg, s.gpioIn, s.btnStatus, s.btnCfg1, s.btnCfg2);
  if (written < 0) {  // an encoding error leaves the buffer undefined
    out[0] = '\0';
    return 0;
  }
  size_t length = 0;
  while (length < size && out[length] != '\0') ++length;
  return static_cast<int>(length);
}

// Times each button press. update() returns how long the press lasted on the sample that sees the
// release, and 0 at every other sample. A press already down at the first sample (the click that
// turned the board on) is not timed.
class PressTimer {
 public:
  unsigned long update(unsigned long nowMs, bool down) {
    if (!seeded_) {
      seeded_ = true;
      ignoring_ = down;
      return 0;
    }
    if (ignoring_) {
      if (!down) ignoring_ = false;
      return 0;
    }
    if (down && !down_) {
      down_ = true;
      startMs_ = nowMs;
      return 0;
    }
    if (!down && down_) {
      down_ = false;
      return nowMs - startMs_;
    }
    return 0;
  }

 private:
  bool seeded_ = false;
  bool ignoring_ = false;
  bool down_ = false;
  unsigned long startMs_ = 0;
};

}  // namespace freeink
