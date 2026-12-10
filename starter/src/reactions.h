// What StackChan does with its face and head, including idle glancing.
#pragma once
#include <Avatar.h>
#include "head.h"

namespace react {

using m5avatar::Expression;

struct Step {
  float yaw, pitch;
  int moveMs, waitMs;
};

struct Reaction {
  const char* name;
  Expression face;
  float mouth;  // 0 closed .. 1 open
  const Step* steps;
  int count;
  int lingerMs;  // how long the face stays after the last step
};

static const Step RUB_STEPS[] = {{-10, 22, 500, 480}, {10, 24, 600, 580}, {-8, 22, 600, 580}, {0, 20, 500, 500}};
static const Step TAP_STEPS[] = {{0, 28, 180, 500}, {14, 20, 400, 700}};
static const Step HOLD_STEPS[] = {{8, 7, 1500, 1600}};
static const Step ANNOYED_STEPS[] = {{-25, 10, 220, 240}, {25, 10, 280, 300}, {-25, 10, 280, 300}, {0, 8, 300, 400}};
static const Step POKE_STEPS[] = {{0, 25, 300, 330}, {0, 8, 300, 330}, {0, 22, 300, 330}, {0, 12, 300, 330}};

static const Step SAD_STEPS[] = {{0, 7, 1400, 1500}, {-12, 7, 900, 1000}, {0, 6, 900, 1200}};

static const Step LIFT_STEPS[] = {{0, 32, 250, 500}, {-20, 12, 450, 500}, {20, 12, 600, 600}, {0, 20, 400, 300}};
static const Step SHAKE_STEPS[] = {{-14, 8, 450, 460}, {12, 22, 500, 520}, {-8, 10, 500, 520}, {0, 14, 600, 600}};
static const Step KNOCK_STEPS[] = {{-28, 20, 350, 800}, {28, 20, 600, 900}, {0, 18, 400, 300}};

#define STEPS(s) s, int(sizeof(s) / sizeof(s[0]))
static const Reaction RUB = {"rub", Expression::Happy, 0.5f, STEPS(RUB_STEPS), 1200};
static const Reaction TAP = {"tap", Expression::Doubt, 0.9f, STEPS(TAP_STEPS), 800};
static const Reaction HOLD = {"hold", Expression::Sleepy, 0.0f, STEPS(HOLD_STEPS), 2500};
static const Reaction ANNOYED = {"annoyed", Expression::Angry, 0.7f, STEPS(ANNOYED_STEPS), 1500};
static const Reaction POKE = {"poke", Expression::Happy, 0.4f, STEPS(POKE_STEPS), 800};
static const Reaction SAD = {"sad", Expression::Sad, 0.0f, STEPS(SAD_STEPS), 2000};
static const Reaction LIFT = {"lift", Expression::Doubt, 1.0f, STEPS(LIFT_STEPS), 800};
static const Reaction SHAKE = {"shake", Expression::Sad, 0.8f, STEPS(SHAKE_STEPS), 1500};
static const Reaction KNOCK = {"knock", Expression::Doubt, 0.3f, STEPS(KNOCK_STEPS), 600};
#undef STEPS

// How it looks while saying something. The order matches MOODS in bridge.py.
struct Mood {
  Expression face;
  float tilt;  // radians, the whole face
  float yaw, pitch;
  bool bounce;
};
static const Mood MOODS[] = {
    {Expression::Neutral, 0.0f, 0, 18, false},   // neutral
    {Expression::Happy, 0.0f, 0, 22, false},     // happy
    {Expression::Happy, 0.0f, 0, 24, true},      // excited
    {Expression::Doubt, 0.16f, 12, 23, false},   // curious
    {Expression::Sad, 0.0f, 0, 8, false},        // sad
    {Expression::Doubt, 0.0f, 0, 32, false},     // surprised
    {Expression::Happy, -0.08f, 0, 30, false},   // proud
    {Expression::Sleepy, 0.1f, -8, 9, false},    // sleepy
};

static m5avatar::Avatar* avatar = nullptr;
static const Reaction* current = nullptr;
static int step = 0;
static uint32_t nextMove = 0;
static const char* last = "none";
static uint32_t total = 0;
static const uint32_t SLEEP_AFTER_MS = 30000;  // without any touch
static uint32_t lastTouch = 0;
static bool asleep = false;

// Someone is touching it, so don't doze off.
static void stayAwake() { lastTouch = millis(); }

// Eyes shut, head settles once, then nothing moves until it's touched.
static void sleep() {
  asleep = true;
  avatar->setRotation(0);
  avatar->setExpression(Expression::Sleepy);
  avatar->setIsAutoBlink(false);
  avatar->setEyeOpenRatio(0);
  avatar->setMouthOpenRatio(0);
  head::moveTo(0, 5, 2000);
}

static void wake() {
  if (!asleep) return;
  asleep = false;
  avatar->setEyeOpenRatio(1);
  avatar->setIsAutoBlink(true);
}

static void begin(m5avatar::Avatar& a) {
  avatar = &a;
  head::moveTo(0, 12, 1200);
  nextMove = millis() + 4000;
  stayAwake();
}

static bool talking = false;  // a conversation is going on

static void face(Expression e) { avatar->setExpression(e); }
static void mouth(float open) { avatar->setMouthOpenRatio(open); }

// Pauses idle glancing and sleep while Rolo listens, thinks and speaks.
static void converse(bool on) {
  if (on == talking) return;
  talking = on;
  wake();
  stayAwake();
  current = nullptr;
  avatar->setRotation(0);
  avatar->setExpression(Expression::Neutral);
  avatar->setMouthOpenRatio(0);
  nextMove = millis() + 3000;
}

static void tilt(float radians) { avatar->setRotation(radians); }

static void play(const Reaction& r) {
  wake();
  stayAwake();
  // Continued rubbing extends the happy sway instead of restarting it.
  if (current == &r && &r == &RUB) {
    if (step == r.count) step = 0;
    return;
  }
  current = &r;
  step = 0;
  nextMove = millis();
  avatar->setRotation(0);
  last = r.name;
  total++;
  avatar->setExpression(r.face);
  avatar->setMouthOpenRatio(r.mouth);
}

// A tap on the head; three in quick succession is one too many.
static void tapped() {
  static uint32_t recent[2] = {0, 0};
  uint32_t now = millis();
  bool tooMany = recent[0] && now - recent[0] < 3000;
  recent[0] = recent[1];
  recent[1] = now;
  play(tooMany || current == &ANNOYED ? ANNOYED : TAP);
}

static void update() {
  head::update();
  if (talking) return stayAwake();
  if (asleep) return;
  if (!current && millis() - lastTouch >= SLEEP_AFTER_MS) return sleep();
  if (int32_t(millis() - nextMove) < 0) return;

  if (!current) {  // idle: glance somewhere new now and then
    head::moveTo(random(-30, 31), random(8, 23), 900);
    nextMove = millis() + random(4000, 9000);
  } else if (step < current->count) {
    const Step& s = current->steps[step++];
    head::moveTo(s.yaw, s.pitch, s.moveMs);
    nextMove = millis() + s.waitMs + (step == current->count ? current->lingerMs : 0);
  } else {
    current = nullptr;
    avatar->setExpression(Expression::Neutral);
    avatar->setMouthOpenRatio(0);
    nextMove = millis() + 3000;
  }
}

}  // namespace react
