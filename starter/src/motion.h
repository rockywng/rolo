// Notices being picked up, shaken, or a knock on the desk, using the motion
// sensor in the head. The head's own movement and the speaker also shake it, so
// nothing is judged while either is busy.
#pragma once
#include <M5Unified.h>

namespace motion {

enum class Event { None, Knock, Lift, Shake };

static float peakJerk = 0, peakSpin = 0;  // biggest since the last status read
static const char* last = "none";

static float length(float x, float y, float z) { return sqrtf(x * x + y * y + z * z); }

// `busy` means any movement right now is our own doing.
static Event poll(bool busy) {
  static float base[3], prev[3];
  static bool settled = false;
  static uint32_t quietSince = 0, readyAt = 0, activeSince = 0, activeAt = 0;
  static uint32_t knockAt = 0, shakeStart = 0;
  static int swings = 0;
  static bool swinging = false;

  uint32_t now = millis();
  if (busy) readyAt = now + 600;
  if (!M5.Imu.update()) return Event::None;
  auto d = M5.Imu.getImuData();
  float a[3] = {d.accel.x, d.accel.y, d.accel.z};
  if (int32_t(now - readyAt) < 0) {
    settled = false;
    activeSince = knockAt = swings = 0;
    return Event::None;
  }
  if (!settled) {  // the resting position changes whenever the head moves
    memcpy(base, a, sizeof(a));
    memcpy(prev, a, sizeof(a));
    settled = true;
    quietSince = now;
  }

  float dev = length(a[0] - base[0], a[1] - base[1], a[2] - base[2]);
  float jerk = length(a[0] - prev[0], a[1] - prev[1], a[2] - prev[2]);
  float spin = length(d.gyro.x, d.gyro.y, d.gyro.z);
  memcpy(prev, a, sizeof(a));
  peakJerk = max(peakJerk, jerk);
  peakSpin = max(peakSpin, spin);

  Event event = Event::None;
  bool wasQuiet = now - quietSince > 500;
  if (jerk > 0.05f || spin > 12) quietSince = now;

  // Shake: several hard swings close together.
  if (dev > 0.7f && !swinging) {
    if (!swings || now - shakeStart > 1200) { swings = 0; shakeStart = now; }
    swings++;
    swinging = true;
  } else if (dev < 0.35f) {
    swinging = false;
  }
  if (swings >= 4) event = Event::Shake;

  // Lifted: it keeps tilting or turning for a while.
  if (dev > 0.18f || spin > 30) {
    if (!activeSince || now - activeAt > 150) activeSince = now;
    activeAt = now;
    if (now - activeSince > 600 && swings < 2) event = Event::Lift;
  }

  // Knock: one sharp jolt out of nowhere, then still again.
  if (jerk > 0.1f && wasQuiet) knockAt = now;
  if (knockAt && now - knockAt > 350) {
    if (dev < 0.08f && spin < 15) event = Event::Knock;
    knockAt = 0;
  }

  if (!activeSince || now - activeAt > 1000)  // follow slow drift while at rest
    for (int i = 0; i < 3; i++) base[i] += 0.02f * (a[i] - base[i]);

  if (event != Event::None) {
    last = event == Event::Shake ? "shake" : event == Event::Lift ? "lift" : "knock";
    readyAt = now + 2500;
  }
  return event;
}

static String status() {
  String s = String("{\"last\":\"") + last + "\",\"peakJerk\":" + String(peakJerk, 3) +
             ",\"peakSpin\":" + String(peakSpin, 1) + "}";
  peakJerk = peakSpin = 0;
  return s;
}

}  // namespace motion
