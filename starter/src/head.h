// Head movement. Wiring, IDs and limits follow M5Stack's StackChan firmware:
// two SCS serial servos on UART1 (TX 6, RX 7), powered through the base's
// IO expander. Angles are in degrees; pitch 0 is level, positive looks up.
#pragma once
#include <M5Unified.h>
#include <Preferences.h>

namespace head {

static const uint8_t YAW = 1, PITCH = 2;

static HardwareSerial bus(1);
static int zeroYaw = 460, zeroPitch = 620;
static bool ready = false;
static uint32_t releaseAt = 0;  // when to switch the motors off; 0 = already off

static void send(uint8_t id, uint8_t instruction, const uint8_t* params, uint8_t n) {
  uint8_t packet[16] = {0xFF, 0xFF, id, uint8_t(n + 2), instruction};
  uint8_t sum = id + n + 2 + instruction;
  for (uint8_t i = 0; i < n; i++) sum += packet[5 + i] = params[i];
  packet[5 + n] = ~sum;
  while (bus.available()) bus.read();
  bus.write(packet, n + 6);
  bus.flush();
}

// Raw position 0..1000, or -1 if the servo doesn't answer.
static int readPosition(uint8_t id) {
  const uint8_t request[] = {56, 2};
  send(id, 0x02, request, 2);
  // Reply: FF FF id 04 error high low checksum. Scanning for the header also
  // skips an echo of our own request.
  uint8_t r[6];
  uint32_t start = millis();
  int n = 0;
  while (millis() - start < 20) {
    if (!bus.available()) continue;
    uint8_t b = bus.read();
    if (n < 2) { n = (b == 0xFF) ? n + 1 : 0; continue; }
    if (n == 2 && b == 0xFF) continue;
    r[n - 2] = b;
    if (n == 3 && b != 4) { n = 0; continue; }
    if (++n == 8) {
      uint8_t sum = r[0] + r[1] + r[2] + r[3] + r[4];
      if (r[0] != id || uint8_t(~sum) != r[5]) return -1;
      int pos = (r[3] << 8) | r[4];
      return pos <= 1000 ? pos : -1;
    }
  }
  return -1;
}

static void setTorque(uint8_t id, bool on) {
  const uint8_t p[] = {40, uint8_t(on)};
  send(id, 0x03, p, 2);
  delay(2);
}

static void writePosition(uint8_t id, int raw, int ms) {
  const uint8_t p[] = {42, uint8_t(raw >> 8), uint8_t(raw), uint8_t(ms >> 8), uint8_t(ms), 0, 0};
  send(id, 0x03, p, 7);
  delay(2);
}

static int toRaw(int zero, float degrees) {
  return constrain(zero + int(degrees * 3.2f), 0, 1000);
}

// Kept well inside the mechanical range (yaw +-128, pitch 3..87).
static void moveTo(float yaw, float pitch, int ms) {
  if (!ready) return;
  setTorque(YAW, true);
  setTorque(PITCH, true);
  writePosition(YAW, toRaw(zeroYaw, constrain(yaw, -45.0f, 45.0f)), ms);
  writePosition(PITCH, toRaw(zeroPitch, constrain(pitch, 5.0f, 35.0f)), ms);
  releaseAt = millis() + ms + 400;
}

static bool moving() { return releaseAt != 0; }

// Motors are only powered up while moving, so a blocked head isn't pushed for long.
static void update() {
  if (releaseAt && int32_t(millis() - releaseAt) >= 0) {
    setTorque(YAW, false);
    setTorque(PITCH, false);
    releaseAt = 0;
  }
}

static bool setupPower() {
  const uint8_t addr = 0x6F;
  for (int i = 0; i < 10; i++, delay(200)) {  // the expander can be slow to boot
    if (M5.In_I2C.bitOn(addr, 0x03, 0x01, 100000) &&  // pin 0 is an output
        M5.In_I2C.bitOn(addr, 0x09, 0x01, 100000) &&  // pull-up
        M5.In_I2C.bitOn(addr, 0x05, 0x01, 100000))    // high: servo power on
      return true;
  }
  return false;
}

static void begin() {
  // Use the centre positions calibrated by the factory firmware, if still stored.
  Preferences prefs;
  if (prefs.begin("servo", true)) {
    zeroYaw = constrain(prefs.getInt("zero_pos_1", zeroYaw), 0, 1000);
    zeroPitch = constrain(prefs.getInt("zero_pos_2", zeroPitch), 0, 1000);
    prefs.end();
  }
  if (!setupPower()) return;
  delay(300);
  bus.begin(1000000, SERIAL_8N1, 7, 6);
  ready = readPosition(YAW) >= 0 && readPosition(PITCH) >= 0;
}

static String status() {
  return String("{\"ready\":") + (ready ? "true" : "false") +
         ",\"yaw\":" + readPosition(YAW) + ",\"pitch\":" + readPosition(PITCH) +
         ",\"zeroYaw\":" + zeroYaw + ",\"zeroPitch\":" + zeroPitch + "}";
}

}  // namespace head
