// The 12 RGB lights on the base, driven through the same IO expander as the
// servo power. Registers follow M5Stack's PY32 driver.
#pragma once
#include <M5Unified.h>

namespace lights {

static const uint8_t ADDR = 0x6F, COUNT = 12;
static bool ready = false;
static uint32_t shown = 0xFF000000;  // impossible colour, so the first one is sent

static void begin() {
  const uint8_t bit = 0x20;  // pin 13, in the high byte of each register pair
  ready = M5.In_I2C.bitOn(ADDR, 0x04, bit, 100000) &&    // output
          M5.In_I2C.bitOff(ADDR, 0x0C, bit, 100000) &&   // no pull-down
          M5.In_I2C.bitOn(ADDR, 0x0A, bit, 100000) &&    // pull-up
          M5.In_I2C.bitOff(ADDR, 0x14, bit, 100000) &&   // push-pull
          M5.In_I2C.writeRegister8(ADDR, 0x24, COUNT, 100000);
}

// Set every light to one 0xRRGGBB colour; only talks to the chip on a change.
static void show(uint32_t rgb) {
  if (!ready || rgb == shown) return;
  shown = rgb;
  uint8_t r = rgb >> 16, g = rgb >> 8, b = rgb;
  uint16_t c = ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3);
  uint8_t data[COUNT * 2];
  for (int i = 0; i < COUNT; i++) {
    data[2 * i] = c & 0xFF;
    data[2 * i + 1] = c >> 8;
  }
  M5.In_I2C.writeRegister(ADDR, 0x30, data, sizeof(data), 100000);
  M5.In_I2C.writeRegister8(ADDR, 0x24, COUNT | 0x40, 100000);  // refresh
}

}  // namespace lights
