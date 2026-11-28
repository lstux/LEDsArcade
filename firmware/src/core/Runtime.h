#pragma once
#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include "Config.h"

class ModeManager;

// Verrou global (spec §2.3) : la boucle de trame le prend pendant
// update/render ; les gestionnaires HTTP le prennent pour lire ou modifier
// l'état. L'envoi aux LEDs se fait hors verrou.
class Lock {
 public:
  Lock();
  ~Lock();
  Lock(const Lock&) = delete;
  Lock& operator=(const Lock&) = delete;
  static void init();

 private:
  static SemaphoreHandle_t mtx_;
};

// État partagé entre la boucle principale et la tâche réseau
// (toujours accédé sous Lock).
struct Runtime {
  Config cfg;
  ModeManager* modes = nullptr;
  uint32_t pendingChanges = 0;  // masque CFG_* à appliquer dans la boucle
  uint32_t saveAt = 0;          // millis() de l'écriture différée, 0 = rien
  uint32_t rebootAt = 0;
  bool factoryReset = false;
  String testPattern;           // "" = pas de test LED
  uint32_t testUntil = 0;
  uint32_t frameMaxUs = 0, frameOverruns = 0;

  void markSave(uint32_t now) { saveAt = now + 2000; if (!saveAt) saveAt = 1; }
};

extern Runtime rt;
