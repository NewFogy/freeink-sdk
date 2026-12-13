// PaperDIY display wiring and board profile, checked against the PM1 model.
#include <Arduino.h>
#include <BoardConfig.h>
#include <BoardPaperDIY.h>
#include <PaperDiyBoard.h>

#include <array>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <vector>

#include "BoardPaperDIYPins.h"
#include "BoardPaperS3Pins.h"
#include "PanelRotation.h"

#define CHECK(cond)                                                                       \
  do {                                                                                    \
    if (!(cond)) {                                                                        \
      (void)std::fprintf(stderr, "%s:%d: check failed: %s\n", __FILE__, __LINE__, #cond); \
      std::abort();                                                                       \
    }                                                                                     \
  } while (0)

namespace {
std::array<uint8_t, 256> regs{};
}

bool hostI2cWrite(uint8_t addr, const std::vector<uint8_t>& bytes) {
  if (addr != 0x6E) return false;
  for (size_t i = 1; i < bytes.size(); ++i) regs[bytes[0] + i - 1] = bytes[i];
  return true;
}

bool hostI2cRead(uint8_t addr, uint8_t reg, uint8_t* out, size_t length) {
  if (addr != 0x6E) return false;
  for (size_t i = 0; i < length; ++i) out[i] = regs[reg + i];
  return true;
}

namespace {
void wiring() {
  const freeink::LgfxEpdConfig& config = freeink::paperDiyLgfxConfig();
  const int8_t data[8] = {6, 14, 7, 12, 9, 11, 8, 10};
  for (int i = 0; i < 8; ++i) CHECK(config.dataPins[i] == data[i]);
  CHECK(config.pinSph == 13);
  CHECK(config.pinSpv == 17);
  CHECK(config.pinLe == 15);
  CHECK(config.pinCl == 16);
  CHECK(config.pinCkv == 18);
  CHECK(config.pinPwr == 46);
  CHECK(config.busHz == 16000000);
  CHECK(config.linePadding == 8);
}

// The layout can be turned 180 degrees (power button at the top). The screen and the
// two keys must turn together, or "up" would page the wrong way.
void flipTurnsTheScreenAndTheKeysTogether() {
#ifndef PAPERDIY_FLIPPED
#error "BoardConfig.h must define PAPERDIY_FLIPPED (1 = turned 180 degrees from the factory layout)"
#endif
  constexpr int VENDOR_UP = 4;    // KEY1 / button A in the vendor demo
  constexpr int VENDOR_DOWN = 3;  // KEY2 / button B
  const auto& input = BoardConfig::PAPER_DIY.input;
  const int rotation = freeink::paperDiyLgfxConfig().rotation;
#if PAPERDIY_FLIPPED
  CHECK(rotation == 2);
  CHECK(input.up == VENDOR_DOWN && input.down == VENDOR_UP);
#else
  CHECK(rotation == 0);
  CHECK(input.up == VENDOR_UP && input.down == VENDOR_DOWN);
#endif
  CHECK(input.up != input.down);
}

void noOutputEnablePin() {
  // GPIO45 is MCLK on the I2S expansion connector. Driving it as OE was a bug in
  // earlier ports; the panel has no OE line on this board.
  CHECK(freeink::paperDiyLgfxConfig().pinOe < 0);
  CHECK(PAPERDIY_EP_OE < 0);
}

void sharesTheParallelBusWithThePaperS3() {
  const int8_t s3[8] = {PAPERS3_EP_D0, PAPERS3_EP_D1, PAPERS3_EP_D2, PAPERS3_EP_D3,
                        PAPERS3_EP_D4, PAPERS3_EP_D5, PAPERS3_EP_D6, PAPERS3_EP_D7};
  const auto& config = freeink::paperDiyLgfxConfig();
  for (int i = 0; i < 8; ++i) CHECK(config.dataPins[i] == s3[i]);
  CHECK(config.pinSph == PAPERS3_EP_SPH && config.pinSpv == PAPERS3_EP_SPV);
  CHECK(config.pinLe == PAPERS3_EP_LE && config.pinCl == PAPERS3_EP_CL);
  CHECK(config.pinCkv == PAPERS3_EP_CKV && config.pinPwr == PAPERS3_EP_PWR);
}

void onlyThePrepareHookIsSet() {
  const auto& power = freeink::paperDiyLgfxConfig().power;
  CHECK(power.prepare != nullptr);
  CHECK(power.powerOn == nullptr);
  CHECK(power.powerOff == nullptr);
}

void prepareHookRaisesThePanelSupplyThroughThePm1() {
  CHECK((regs[freeink::m5pm1::REG_GPIO_OUT] & freeink::paperdiy::EPD_PWR_PIN) == 0);
  CHECK(freeink::paperDiyLgfxConfig().power.prepare());
  CHECK((regs[freeink::m5pm1::REG_GPIO_OUT] & freeink::paperdiy::EPD_PWR_PIN) != 0);
}

void profile() {
  const auto& p = BoardConfig::PAPER_DIY;
  CHECK(p.board == BoardConfig::Board::PaperDiy);
  CHECK(p.displayController == BoardConfig::DisplayController::LgfxEpd);
  CHECK(p.displayWidth == 960 && p.displayHeight == 540);
  CHECK(p.inputStyle == BoardConfig::InputStyle::DigitalTwoButton);
  CHECK(p.touch.controller == BoardConfig::TouchController::None);
  // SD over SPI, no power gate.
  CHECK(p.sd.sclk == 39 && p.sd.miso == 40 && p.sd.mosi == 38 && p.sd.cs == 47);
  CHECK(p.sd.powerEnable == BoardConfig::PIN_UNASSIGNED);
  CHECK(p.sdmmc.busWidth == 0);
  // Battery, charger and USB are all answered by the PM1, so no ADC or status pin.
  CHECK(p.batteryAdc == BoardConfig::PIN_UNASSIGNED);
  CHECK(p.batteryChargeStatus == BoardConfig::PIN_UNASSIGNED);
  CHECK(p.usbDetect == BoardConfig::PIN_UNASSIGNED);
  // Nothing on this board is a frontlight, audio, LED or sensor.
  CHECK(p.frontlight.gpio == BoardConfig::PIN_UNASSIGNED);
  CHECK(p.sensors.rtcType == BoardConfig::RtcType::None && p.sensors.imuType == BoardConfig::ImuType::None);
  CHECK(p.sensors.rtcAddr == 0 && p.sensors.imuAddr == 0);
  CHECK(BoardConfig::ACTIVE.board == BoardConfig::Board::PaperDiy);
}

void selectingTheDeviceWorks() {
  CHECK(BoardConfig::selectDevice(BoardConfig::Board::PaperDiy));
  CHECK(BoardConfig::isPaperDiy());
  CHECK(!BoardConfig::selectDevice(BoardConfig::Board::XteinkX4));  // not compiled into this binary
  CHECK(BoardConfig::isPaperDiy());
}

void framebufferBudget() {
  // 960x540 at one bit per pixel.
  CHECK(BoardConfig::MAX_FRAMEBUFFER_BYTES >= 960u * 540u / 8u);
}

// The panel is 960x540 landscape and can be turned half a turn. A quarter turn would make the
// driver treat it as portrait and misdraw, so only 0 and 2 are accepted.
void onlyHalfTurnsAreAcceptedForThePanel() {
  CHECK(freeink::panelRotationIsSupported(0));
  CHECK(freeink::panelRotationIsSupported(2));
  for (unsigned turns : {1u, 3u, 4u, 6u, 7u, 255u})
    CHECK(!freeink::panelRotationIsSupported(static_cast<uint8_t>(turns)));
}
}  // namespace

int main() {
  onlyHalfTurnsAreAcceptedForThePanel();
  wiring();
  flipTurnsTheScreenAndTheKeysTogether();
  noOutputEnablePin();
  sharesTheParallelBusWithThePaperS3();
  onlyThePrepareHookIsSet();
  prepareHookRaisesThePanelSupplyThroughThePm1();
  profile();
  selectingTheDeviceWorks();
  framebufferBudget();
  std::puts("PaperDIY display wiring and profile passed");
  return 0;
}
