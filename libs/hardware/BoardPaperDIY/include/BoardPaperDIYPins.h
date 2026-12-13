#pragma once

// M5Stack PaperDIY (K159) pin map: the parallel-EPD bus pins that do not live in
// the BoardProfile. Keys, SD and the PM1 I2C pins are in BoardConfig::PAPER_DIY
// and M5Pm1.h.
//
// Source: M5GFX board_M5PaperDIY autodetect. The panel supply (EPD_PWR) is the
// PM1's GPIO2, handled in PaperDiyBoard.h. There is no output-enable pin: M5GFX
// stopped driving GPIO45 as OE (it is MCLK on the I2S expansion connector).

// ED047TC1 8-bit parallel data bus, D0..D7 (same wiring as the PaperS3).
// Source: M5GFX esp32s3_board_data.hpp:424-438 (display_data0..7, sph, cl, le, spv, ckv, oe, pwr; tag 0.3.1).
#define PAPERDIY_EP_D0 6
#define PAPERDIY_EP_D1 14
#define PAPERDIY_EP_D2 7
#define PAPERDIY_EP_D3 12
#define PAPERDIY_EP_D4 9
#define PAPERDIY_EP_D5 11
#define PAPERDIY_EP_D6 8
#define PAPERDIY_EP_D7 10

// Source: the same M5GFX block (esp32s3_board_data.hpp:430-438). The signal names beside each pin come from
// the earlier port and are UNSOURCED: the ED047TC1 panel datasheet has not been read.
#define PAPERDIY_EP_SPH 13   // XSTL: start pulse, horizontal
#define PAPERDIY_EP_CL 16    // XCL: pixel clock
#define PAPERDIY_EP_LE 15    // XLE: latch enable
#define PAPERDIY_EP_SPV 17   // start pulse, vertical
#define PAPERDIY_EP_CKV 18   // vertical clock
#define PAPERDIY_EP_OE (-1)  // not connected
#define PAPERDIY_EP_PWR 46   // BST_EN: e-paper boost converter enable
