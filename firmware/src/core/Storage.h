#pragma once
#include "Config.h"

// Persistance NVS (spec §10). La configuration est un document JSON versionné ;
// les meilleurs scores sont stockés à part pour ne réécrire que ce qui change.
namespace Storage {
bool loadConfig(Config& cfg);
bool saveConfig(const Config& cfg);
void eraseConfig();
uint32_t loadHighscore(const char* game);
void saveHighscore(const char* game, uint32_t score);
}  // namespace Storage
