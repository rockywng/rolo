// StackChan starter: a face that looks around and reacts to touch, with
// firmware updates over Wi-Fi.
// Keep setupUpdates() and server.handleClient() in every new version,
// otherwise the next change needs the USB cable again.
#include <M5Unified.h>
#include <Avatar.h>
#include <WiFi.h>
#include <WiFiManager.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <HTTPUpdateServer.h>
#include "secrets.h"
#include "head.h"
#include "head_touch.h"
#include "reactions.h"
#include "voice.h"
#include "motion.h"

using namespace m5avatar;

static const char* HOSTNAME = "stackchan";

Avatar avatar;
WebServer server(80);
HTTPUpdateServer updater;

static void setupWifi() {
  M5.Display.setTextSize(2);
  M5.Display.println("Connecting to Wi-Fi...");

  WiFiManager wm;
  wm.setAPCallback([](WiFiManager*) {
    M5.Display.fillScreen(TFT_BLACK);
    M5.Display.setCursor(0, 0);
    M5.Display.println("Wi-Fi setup\n");
    M5.Display.println("On your phone, join:");
    M5.Display.println("  StackChan-Setup");
    M5.Display.println("Password:");
    M5.Display.println("  " OTA_PASSWORD);
    M5.Display.println("\nThen pick your network.");
  });
  // Retry after 5 minutes if nobody completes setup (e.g. router was off).
  wm.setConfigPortalTimeout(300);
  if (!wm.autoConnect("StackChan-Setup", OTA_PASSWORD)) ESP.restart();
}

static void setupUpdates() {
  MDNS.begin(HOSTNAME);
  updater.setup(&server, "/update", OTA_USER, OTA_PASSWORD);
  // For checking things remotely. POST /react?name=rub (tap, hold, annoyed,
  // poke) plays a reaction.
  server.on("/status", [] {
    if (!server.authenticate(OTA_USER, OTA_PASSWORD)) return server.requestAuthentication();
    server.send(200, "application/json",
                String("{\"head\":") + head::status() +
                    ",\"touchReady\":" + (headtouch::ready ? "true" : "false") +
                    ",\"touchRaw\":" + headtouch::raw + ",\"asleep\":" + (react::asleep ? "true" : "false") + ",\"reactions\":" + react::total +
                    ",\"voice\":\"" + voice::name() +
                    "\",\"last\":\"" + react::last + "\",\"lights\":" + (lights::ready ? "true" : "false") +
                    ",\"motion\":" + motion::status() + "}");
  });
  // POST /light?rgb=RRGGBB sets the night light.
  server.on("/light", HTTP_POST, [] {
    if (!server.authenticate(OTA_USER, OTA_PASSWORD)) return server.requestAuthentication();
    voice::nightLight = strtoul(server.arg("rgb").c_str(), nullptr, 16) & 0xFFFFFF;
    server.send(200, "text/plain", "ok");
  });
  server.on("/react", HTTP_POST, [] {
    if (!server.authenticate(OTA_USER, OTA_PASSWORD)) return server.requestAuthentication();
    const react::Reaction* all[] = {&react::RUB, &react::TAP, &react::HOLD, &react::ANNOYED,
                                    &react::POKE, &react::SAD,
                                    &react::LIFT, &react::SHAKE, &react::KNOCK};
    for (auto r : all) {
      if (server.arg("name") == r->name) {
        react::play(*r);
        voice::remark(r->name);
        return server.send(200, "text/plain", "ok");
      }
    }
    server.send(404, "text/plain", "unknown reaction");
  });
  server.begin();
  MDNS.addService("http", "tcp", 80);
}

void setup() {
  M5.begin();
  setupWifi();
  setupUpdates();

  M5.Display.fillScreen(TFT_BLACK);
  M5.Display.setCursor(0, 0);
  M5.Display.println("Connected. IP address:");
  M5.Display.println(WiFi.localIP());
  delay(8000);

  avatar.init();
  head::begin();
  headtouch::begin();
  react::begin(avatar);
  WiFi.setSleep(false);
  voice::begin();
  lights::begin();
}

void loop() {
  M5.update();
  server.handleClient();

  voice::update();

  auto gesture = headtouch::poll();
  if (react::talking) gesture = headtouch::Gesture::None;
  switch (gesture) {
    case headtouch::Gesture::Tap:  react::tapped();          break;
    case headtouch::Gesture::Rub:  react::play(react::RUB);  break;
    case headtouch::Gesture::Hold: react::play(react::HOLD); break;
    default: break;
  }

  // Tap the screen to say hi.
  auto touch = M5.Touch.getDetail();
  if (!react::talking && (touch.wasClicked() || touch.wasHold())) react::play(react::POKE);
  if (touch.isPressed() || headtouch::raw) react::stayAwake();

  static uint32_t touchedAt = 0;
  if (touch.isPressed() || headtouch::raw) touchedAt = millis();
  bool busy = head::moving() || M5.Speaker.isPlaying() || react::talking ||
              (touchedAt && millis() - touchedAt < 600);
  switch (motion::poll(busy)) {
    case motion::Event::Lift:  react::play(react::LIFT);  voice::remark("lift");  break;
    case motion::Event::Shake: react::play(react::SHAKE); voice::remark("shake"); break;
    case motion::Event::Knock: react::play(react::KNOCK); voice::remark("knock"); break;
    default: break;
  }

  react::update();
  delay(5);
}
