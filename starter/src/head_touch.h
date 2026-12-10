// The touch strip on top of the head: an Si12T sensor with three zones.
// Setup values follow M5Stack's StackChan firmware.
#pragma once
#include <M5Unified.h>

namespace headtouch {

enum class Gesture { None, Tap, Rub, Hold };

static const uint8_t ADDR = 0x68;
static bool ready = false;
static uint8_t raw = 0;  // last reading, 2 bits per zone

static bool write(uint8_t reg, uint8_t value) {
  return M5.In_I2C.writeRegister8(ADDR, reg, value, 100000);
}

static void begin() {
  bool ok = true;
  for (uint8_t reg = 0x0A; reg <= 0x0F; reg++) ok &= write(reg, 0x00);  // enable channels
  ok &= write(0x09, 0x0F);
  ok &= write(0x09, 0x07);
  ok &= write(0x08, 0x22);
  for (uint8_t reg = 0x02; reg <= 0x06; reg++) ok &= write(reg, 0x33);  // sensitivity
  ready = ok;
}

// Call every loop. Rub repeats while the stroking continues.
static Gesture poll() {
  static uint32_t nextRead = 0, touchedAt = 0;
  static int samples = 0, anchor = 0;
  static bool rubbed = false, held = false;

  if (!ready || int32_t(millis() - nextRead) < 0) return Gesture::None;
  nextRead = millis() + 40;
  raw = M5.In_I2C.readRegister8(ADDR, 0x10, 100000);

  int a = raw & 3, b = (raw >> 2) & 3, c = (raw >> 4) & 3;
  int total = a + b + c;

  if (!total) {
    // At least two samples, so a single glitch doesn't count.
    bool tap = samples >= 2 && !rubbed && !held && millis() - touchedAt < 600;
    samples = 0;
    rubbed = held = false;
    return tap ? Gesture::Tap : Gesture::None;
  }

  int position = (c - a) * 100 / total;  // -100 (one end) .. 100 (the other)
  if (samples++ == 0) {
    touchedAt = millis();
    anchor = position;
  } else if (abs(position - anchor) > 40) {
    anchor = position;
    rubbed = true;
    return Gesture::Rub;
  }
  if (!rubbed && !held && millis() - touchedAt > 1200) {
    held = true;
    return Gesture::Hold;
  }
  return Gesture::None;
}

}  // namespace headtouch
