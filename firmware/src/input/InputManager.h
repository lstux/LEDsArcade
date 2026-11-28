#pragma once
#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include "../core/Config.h"
#include "../core/Events.h"

class IRrecv;

struct IrStatus {
  bool enabled = false;
  bool learning = false;
  Key learnKey = Key::NONE;
  uint64_t lastValue = 0;
  int16_t lastProto = -1;
  uint16_t lastBits = 0;
  String lastProtoName;
  uint32_t lastMs = 0;
  uint32_t seq = 0;          // incrémenté à chaque code reçu
  uint32_t learnedSeq = 0;   // incrémenté à chaque code appris
  Key lastLearned = Key::NONE;
};

// Input Manager (spec §6) : boutons, IR et Web produisent les mêmes
// InputEvent. Tout le traitement se fait dans la boucle principale ;
// seule postWeb() peut être appelée depuis une autre tâche.
class InputManager {
 public:
  void begin(Config& cfg);
  void reconfigure();  // relit cfg.input
  void poll(uint32_t now);
  bool next(InputEvent& ev);

  // Thread-safe (tâche réseau). phase : 0 press, 1 hold, 2 release.
  void postWeb(Key k, uint8_t phase, uint8_t player);
  void postWebReleaseAll();

  void startLearn(Key k);
  void cancelLearn();
  const IrStatus& ir() const { return ir_; }
  bool anyButtonHeldAtBoot();
  uint32_t lastActivity() const { return lastActivity_; }

 private:
  struct Btn {
    ButtonCfg cfg;
    bool raw = false, stable = false;
    uint32_t changed = 0, pressedAt = 0, lastRep = 0;
    bool longFired = false;
  };
  struct Held {
    Key key = Key::NONE;
    Source src = Source::INTERNAL;
    uint8_t player = 1;
    uint32_t since = 0, lastRep = 0, lastSeen = 0;
    bool active = false;
  };
  struct WebMsg {
    Key key;
    uint8_t phase;
    uint8_t player;
  };

  void emit(Key k, Phase p, Source s, uint8_t player, uint32_t now);
  void pollButtons(uint32_t now);
  void pollIr(uint32_t now);
  void pollWeb(uint32_t now);
  void pollHeld(uint32_t now);
  Held* findHeld(Key k, Source s, uint8_t player);
  void pressHeld(Key k, Source s, uint8_t player, uint32_t now);
  void releaseHeld(Held& h, uint32_t now);

  Config* cfg_ = nullptr;
  std::vector<Btn> btns_;
  Held held_[8];
  InputEvent q_[48];
  uint8_t qHead_ = 0, qTail_ = 0;
  QueueHandle_t webQ_ = nullptr;
  IRrecv* irrecv_ = nullptr;
  int8_t irPin_ = -1;
  IrStatus ir_;
  Key irHeldKey_ = Key::NONE;
  uint32_t lastActivity_ = 0;
};

extern InputManager input;
