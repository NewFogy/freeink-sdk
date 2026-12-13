#include <BoardConfig.h>
#include <BoardPaperDIY.h>
#include <PaperDiyBoard.h>

#include "BoardPaperDIYPins.h"

namespace {

// EPD_PWR is a PM1 GPIO, so it is raised before the bus runs its own sequence
// for the ESP-side rails. powerOn and powerOff stay null: the stock sequence
// handles the boost converter and panel signals.
bool prepareEpdPower() {
  const bool ok = freeink::paperdiy::enableEpdPowerWithRetries();
  // Without the panel supply the screen stays blank, so say so where the serial log shows it.
  if (!ok) Serial.printf("[EPD] ERROR: the panel supply (PM1 GPIO2) could not be switched on; the screen stays dark\n");
  return ok;
}

}  // namespace

namespace freeink {

const LgfxEpdConfig& paperDiyLgfxConfig() {
  static const LgfxEpdConfig config = {
      {PAPERDIY_EP_D0, PAPERDIY_EP_D1, PAPERDIY_EP_D2, PAPERDIY_EP_D3, PAPERDIY_EP_D4, PAPERDIY_EP_D5, PAPERDIY_EP_D6,
       PAPERDIY_EP_D7},
      PAPERDIY_EP_SPH,
      PAPERDIY_EP_SPV,
      PAPERDIY_EP_OE,
      PAPERDIY_EP_LE,
      PAPERDIY_EP_CL,
      PAPERDIY_EP_CKV,
      PAPERDIY_EP_PWR,
      16000000,  // busHz: M5GFX's bus_speed for this board
      8,         // linePadding: M5GFX's line_padding for this board
      // rotation 0 is the SDK's native-landscape convention (960x540). M5GFX ships
      // the device portrait (offset_rotation=3); confirm on hardware. The flipped layout
      // turns the panel a further 180 degrees (two quarter turns).
      PAPERDIY_FLIPPED ? 2 : 0,
      {&prepareEpdPower, nullptr, nullptr},
  };
  return config;
}

}  // namespace freeink
