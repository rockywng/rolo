// Talking: streams the microphone to the bridge program on the PC and plays
// the answers it sends back. The mic is only on while the bridge is connected
// and has given the password.
#pragma once
#include <M5Unified.h>
#include <WiFi.h>
#include "secrets.h"
#include "reactions.h"
#include "lights.h"
#include "clips.h"

namespace voice {

using m5avatar::Expression;

enum class State { Offline, Idle, Listening, Thinking, Speaking };

static const size_t CHUNK = 512;  // samples at 16 kHz
static const size_t MAX_SPEECH = 2 * 1024 * 1024;
static const uint32_t SPEECH_RATE = 22050;

static WiFiServer server(3333);
static WiFiClient client;
static State state = State::Offline;
static uint32_t stateSince = 0;

static int16_t mic[3][CHUNK];
static int micNext = 0, micFilled = 0;

static uint8_t header[5];
static size_t headerLen = 0, bodyLen = 0, bodyGot = 0;
// Two buffers, so the next sentence arrives while this one is playing.
static uint8_t* speech[2] = {nullptr, nullptr};
static int playing = 0;        // buffer being (or last) played
static size_t playLen = 0;     // its size in bytes
static size_t queuedLen = 0;   // size of the one waiting in the other buffer

static uint8_t mood = 1;  // happy unless the PC says otherwise

static void showMood() {
  const react::Mood& m = react::MOODS[mood];
  react::face(m.face);
  react::tilt(m.tilt);
  head::moveTo(m.yaw, m.pitch, 400);
}

static bool alerting = false;    // announcing a timer or reminder
static uint32_t nightLight = 0;  // colour left on when nothing else is happening

static bool remarking = false;  // saying one of the built-in lines
static clips::Clip remarked;
static uint32_t remarkedAt = 0;

static void micOn() {
  remarking = false;
  if (M5.Mic.isEnabled() && M5.Mic.isRunning()) return;
  M5.Speaker.end();
  M5.Mic.begin();
  micNext = micFilled = 0;
}

static void speakerOn() {
  remarking = false;
  while (M5.Mic.isRecording()) delay(1);
  M5.Mic.end();
  M5.Speaker.begin();
  M5.Speaker.setVolume(180);
}

// Say one of the built-in lines for a movement. Works without the PC.
static void remark(const char* reaction) {
  if (react::talking) return;
  const clips::Clip* set = strcmp(reaction, "lift") == 0    ? clips::LIFT
                           : strcmp(reaction, "shake") == 0 ? clips::SHAKE
                           : strcmp(reaction, "knock") == 0 ? clips::KNOCK
                                                            : nullptr;
  if (!set) return;
  static int previous = 0;
  previous = (previous + 1 + random(2)) % 3;  // never the same line twice running
  speakerOn();
  remarked = set[previous];
  remarking = true;
  remarkedAt = millis();
  M5.Speaker.playRaw(remarked.samples, remarked.count, SPEECH_RATE);
}

static void finishRemark() {
  size_t at = size_t(millis() - remarkedAt) * SPEECH_RATE / 1000;
  int peak = 0;
  for (size_t i = at; i < min(at + 600, remarked.count); i += 4) peak = max(peak, abs(int(remarked.samples[i])));
  react::mouth(min(peak / 14000.0f, 1.0f));
  if (millis() - remarkedAt < 200 || M5.Speaker.isPlaying()) return;
  remarking = false;
  react::mouth(0);
  if (state == State::Offline) M5.Speaker.end();
  else micOn();
}

static void enter(State next) {
  state = next;
  stateSince = millis();
}

static void idle() {
  alerting = false;
  micOn();
  react::converse(false);
  enter(State::Idle);
}

static void drop() {
  client.stop();
  if (M5.Speaker.isRunning()) M5.Speaker.stop();
  while (M5.Mic.isRecording()) delay(1);
  M5.Mic.end();
  react::converse(false);
  headerLen = 0;
  queuedLen = 0;
  alerting = false;
  enter(State::Offline);
}

static void begin() {
  for (auto& buffer : speech) buffer = static_cast<uint8_t*>(ps_malloc(MAX_SPEECH));
  M5.Speaker.end();
  server.begin();
}

static void accept() {
  WiFiClient incoming = server.available();
  if (!incoming) return;
  incoming.setTimeout(1);  // seconds
  String line = incoming.readStringUntil('\n');
  if (line != String("AUTH ") + OTA_PASSWORD) {
    incoming.stop();
    return;
  }
  if (state != State::Offline) drop();
  client = incoming;
  client.setNoDelay(true);
  idle();
}

// Messages from the PC: 1 byte type, 4 bytes length, payload.
static void startMessage(char type) {
  if (type == 'L') {  // waiting to hear you
    micOn();
    react::converse(true);
    react::face(Expression::Happy);
    react::tilt(0);
    head::moveTo(0, 25, 300);
    enter(State::Listening);
  } else if (type == 'T') {
    react::converse(true);
    mood = 1;
    react::face(Expression::Doubt);
    react::tilt(0.16f);  // curious about the question
    head::moveTo(14, 22, 500);
    enter(State::Thinking);
  } else if (type == 'A') {  // a timer or reminder is due
    alerting = true;
    react::converse(true);
    react::face(Expression::Happy);
    enter(State::Thinking);
  } else if (type == 'I') {
    idle();
  } else if (type == 'F') {  // asked something and got no answer
    idle();
    react::play(react::SAD);
  } else if (type == 'Z') {  // said goodnight
    idle();
    react::sleep();
  }
}

static void play() {
  playing = 1 - playing;
  playLen = queuedLen;
  queuedLen = 0;
  speakerOn();
  react::converse(true);
  showMood();
  M5.Speaker.playRaw(reinterpret_cast<const int16_t*>(speech[playing]), playLen / 2, SPEECH_RATE);
  enter(State::Speaking);
}

static void receive() {
  // Leave later messages unread while a piece of speech is already waiting.
  while (!queuedLen && client.available()) {
    if (headerLen < 5) {
      // While talking, only take in more speech; other messages wait their turn.
      if (state == State::Speaking && headerLen == 0 && client.peek() != 'S' && client.peek() != 'M') return;
      header[headerLen++] = client.read();
      if (headerLen < 5) continue;
      memcpy(&bodyLen, header + 1, 4);
      bodyGot = 0;
      if (!speech[0] || !speech[1] || bodyLen > MAX_SPEECH) return drop();
      if (bodyLen == 0) {
        headerLen = 0;
        startMessage(header[0]);
      }
      continue;
    }
    uint8_t* into = speech[1 - playing];
    int n = client.read(into + bodyGot, min(size_t(client.available()), bodyLen - bodyGot));
    if (n <= 0) break;
    bodyGot += n;
    if (bodyGot < bodyLen) continue;
    headerLen = 0;
    if (header[0] == 'S') queuedLen = bodyLen;
    if (header[0] == 'C' && bodyLen == 3) nightLight = (into[0] << 16) | (into[1] << 8) | into[2];
    if (header[0] == 'M' && bodyLen == 1 && into[0] < sizeof(react::MOODS) / sizeof(react::MOODS[0])) {
      mood = into[0];
      if (state == State::Speaking) showMood();
    }
  }
}

static void stream() {
  // record() queues a buffer; with two queued, the third back is complete.
  if (M5.Mic.isRecording() >= 2) return;
  if (!M5.Mic.record(mic[micNext], CHUNK, 16000)) return;
  micNext = (micNext + 1) % 3;
  if (micFilled < 2) {
    micFilled++;
    return;
  }
  client.write(reinterpret_cast<const uint8_t*>(mic[micNext]), CHUNK * 2);
}

// Open the mouth in time with the loudness of what's playing.
static void lipSync() {
  static uint32_t next = 0;
  if (int32_t(millis() - next) < 0) return;
  next = millis() + 60;
  size_t total = playLen / 2;
  size_t at = size_t(millis() - stateSince) * SPEECH_RATE / 1000;
  const int16_t* samples = reinterpret_cast<const int16_t*>(speech[playing]);
  static uint32_t nextBounce = 0;
  static bool up = false;
  if (react::MOODS[mood].bounce && int32_t(millis() - nextBounce) >= 0) {
    up = !up;
    head::moveTo(up ? 8 : -8, up ? 30 : 18, 300);
    nextBounce = millis() + 420;
  }
  int peak = 0;
  for (size_t i = at; i < min(at + 600, total); i += 4) peak = max(peak, abs(int(samples[i])));
  react::mouth(min(peak / 14000.0f, 1.0f));
}

// What the base lights show, plus an excited wiggle while announcing.
static void effects() {
  uint32_t now = millis();
  uint32_t colour = nightLight;
  if (alerting) {
    colour = (now / 250) % 2 ? 0x806000 : 0x000000;
    static uint32_t nextWiggle = 0;
    static bool left = false;
    if (int32_t(now - nextWiggle) >= 0) {
      left = !left;
      head::moveTo(left ? -18 : 18, 20, 350);
      nextWiggle = now + 450;
    }
  } else if (state == State::Listening) {
    colour = 0x003070;
  } else if (state == State::Thinking) {
    uint32_t level = abs(int(now % 1200) - 600) / 8 + 10;  // gentle pulse
    colour = (level << 16) | level;
  } else if (state == State::Speaking) {
    colour = 0x005020;
  }
  static uint32_t next = 0;
  if (int32_t(now - next) < 0) return;
  next = now + 60;
  lights::show(colour);
}

static void update() {
  effects();
  accept();
  if (remarking) finishRemark();
  if (state == State::Offline) return;
  if (!client.connected()) return drop();

  receive();
  if (state == State::Offline) return;
  if (state == State::Speaking) {
    lipSync();
    if (!M5.Speaker.isPlaying() && millis() - stateSince > 200) {
      // The PC says what comes next: more speech, listen, or sleep.
      react::mouth(0);
      enter(State::Thinking);
    }
    return;
  }
  if (queuedLen) return play();
  if (!remarking && (state == State::Idle || state == State::Listening)) stream();
  // Don't stay stuck if the PC never answers.
  if ((state == State::Thinking || state == State::Listening) && millis() - stateSince > 60000) idle();
}

static const char* name() {
  static const char* names[] = {"offline", "idle", "listening", "thinking", "speaking"};
  return names[int(state)];
}

}  // namespace voice
