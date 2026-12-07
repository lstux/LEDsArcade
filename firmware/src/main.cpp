// LEDArcade – firmware open source pour matrices de LEDs adressables.
// Licence GPL-3.0. Voir docs/ et README.md.
#include <Arduino.h>
#include "core/ModeManager.h"
#include "core/Runtime.h"
#include "core/Storage.h"
#include "display/Display.h"
#include "input/InputManager.h"
#include "network/Network.h"
#include "sensors/Sensors.h"
#include "update/Updater.h"

static ModeManager* modes = nullptr;
static uint32_t lastFrame = 0;
static String lastSsid, lastHostname;

// Motifs de test LED (WebApp > Affichage > Test).
static void drawTestPattern(Display& d, const String& p, uint32_t now) {
  const int W = d.width(), H = d.height();
  d.clear();
  if (p == "rgb") {
    static const RGB seq[4] = {RGB(255, 0, 0), RGB(0, 255, 0), RGB(0, 0, 255), RGB(255, 255, 255)};
    d.fill(seq[(now / 1000) % 4]);
  } else if (p == "corners") {
    // Haut-gauche rouge + flèche vers la droite, haut-droite vert,
    // bas-gauche bleu, bas-droite blanc.
    d.drawLine(0, 0, min(W - 1, 4), 0, RGB(255, 0, 0));
    d.setPixel(0, 1, RGB(255, 0, 0));
    d.setPixel(W - 1, 0, RGB(0, 255, 0));
    d.setPixel(0, H - 1, RGB(0, 0, 255));
    d.setPixel(W - 1, H - 1, RGB(255, 255, 255));
  } else if (p == "scan") {
    // Un point parcourt la matrice ligne par ligne, de gauche à droite.
    int i = (now / 40) % (W * H);
    d.setPixel(i % W, i / W, RGB(255, 255, 255));
    for (int y = 0; y < i / W; y++) d.setPixel(0, y, RGB(40, 0, 0));
  } else if (p == "grid") {
    for (int y = 0; y < H; y++)
      for (int x = 0; x < W; x++)
        if (x % 8 == 0 || y % 8 == 0) d.setPixel(x, y, RGB(60, 60, 60));
    char b[12];
    snprintf(b, sizeof b, "%dX%d", W, H);
    d.drawText(1, 1, b, RGB(255, 160, 0));
  }
}

void setup() {
  Serial.begin(115200);
  Serial.printf("\n[LEDArcade] version %s (%s)\n", Upd::current(), LEDARCADE_TARGET);
  Lock::init();

  if (!Storage::loadConfig(rt.cfg)) {
    Serial.println("[cfg] aucune configuration : valeurs par défaut");
    rt.cfg.setDefaults();
  }
  Upd::begin();
  lastSsid = rt.cfg.net.ssid;
  lastHostname = rt.cfg.net.hostname;

  display.begin(rt.cfg.display);
  input.begin(rt.cfg);
  Sensors::begin(rt.cfg);  // avant les modes : les jeux proposés dépendent des modules présents

  // Bouton maintenu 2 s au démarrage : force le point d'accès.
  bool forceAp = false;
  if (input.anyButtonHeldAtBoot()) {
    uint32_t t0 = millis();
    while (input.anyButtonHeldAtBoot() && millis() - t0 < 2000) {
      display.clear();
      display.fillRect(0, 0, (display.width() * (millis() - t0)) / 2000, display.height(), RGB(255, 120, 0));
      display.show();
      delay(20);
    }
    forceAp = millis() - t0 >= 2000;
    input.reconfigure();
  }

  modes = new ModeManager(rt.cfg, Sensors::motion(), Sensors::env());
  rt.modes = modes;
  modes->begin();
  modes->showMessage("LEDARCADE", RGB(0, 160, 255), 1);

  Net::begin(forceAp);
  lastFrame = millis();
}

void loop() {
  const uint32_t now = millis();
  Net::loop(now);
  Upd::tick(now, Net::staConnected());  // peut bloquer pendant un téléchargement

  const uint32_t period = 1000 / max<uint8_t>(10, rt.cfg.display.fps);
  if (now - lastFrame < period) {
    vTaskDelay(1);
    return;
  }
  const uint32_t dt = min<uint32_t>(now - lastFrame, 200);
  lastFrame = now;
  const uint32_t t0 = micros();

  {
    Lock l;
    // Changements de configuration reçus de la WebApp.
    uint32_t ch = rt.pendingChanges;
    rt.pendingChanges = 0;
    if (ch & CFG_DISPLAY) {
      display.reconfigure(rt.cfg.display);
      modes->displayChanged();
    }
    if (ch & CFG_INPUT) input.reconfigure();
    if (ch & CFG_CLOCK) Net::applyTime();
    if (ch & CFG_SENSORS) Sensors::reconfigure(rt.cfg);
    if (ch & CFG_NET) {
      if (rt.cfg.net.ssid != lastSsid) rt.rebootAt = now + 1500;
      else if (rt.cfg.net.hostname != lastHostname) Net::applyHostname();
      lastSsid = rt.cfg.net.ssid;
      lastHostname = rt.cfg.net.hostname;
    }

    // Entrées.
    static uint32_t learnedSeq = 0;
    Sensors::poll(now, rt.cfg);
    if (Sensors::consumeConfigChanged()) rt.markSave(now);
    input.poll(now);
    InputEvent ev;
    while (input.next(ev)) modes->handleInput(ev, now);
    if (input.ir().learnedSeq != learnedSeq) {
      learnedSeq = input.ir().learnedSeq;
      rt.markSave(now);
    }

    // Rendu.
    if (Upd::busy()) {
      Upd::drawProgress();
    } else if (rt.testPattern.length() && (int32_t)(rt.testUntil - now) > 0) {
      display.setBrightness(rt.cfg.display.brightness);
      drawTestPattern(display, rt.testPattern, now);
    } else {
      rt.testPattern = "";
      modes->frame(dt, now, display);
    }
    if (modes->consumeConfigDirty()) rt.markSave(now);

    // Écriture différée de la configuration (limite l'usure de la Flash).
    if (rt.saveAt && (int32_t)(now - rt.saveAt) >= 0) {
      rt.saveAt = 0;
      Storage::saveConfig(rt.cfg);
      Serial.println("[cfg] configuration sauvegardée");
    }
  }

  // Budget de trame (spec §2.3) : update + render, hors envoi aux LEDs.
  const uint32_t us = micros() - t0;
  if (us > rt.frameMaxUs) rt.frameMaxUs = us;
  if (us > period * 500) rt.frameOverruns++;

  display.show();

  if (rt.rebootAt && (int32_t)(now - rt.rebootAt) >= 0) {
    if (rt.factoryReset) Storage::eraseConfig();
    else if (rt.saveAt) Storage::saveConfig(rt.cfg);
    display.clear();
    display.show();
    delay(100);
    ESP.restart();
  }
}
