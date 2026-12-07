#pragma once
// Mesures d'environnement (température, humidité, pression) venant de capteurs optionnels.
// Portable : l'horloge n'en connaît que cette structure.
#include <cstdint>

struct EnvState {
  bool hasTemp = false, hasHum = false, hasPress = false;
  float tempC = 0;      // calibrage appliqué
  float hum = 0;        // %
  float pressHpa = 0;   // ramenée au niveau de la mer (altitude configurée)
  bool trendValid = false;
  float trend = 0;      // variation de la pression, hPa sur 3 h
  const char* tempSrc = "";
};

// Tendance : -1 baisse, 0 stable, +1 hausse (seuil 1 hPa / 3 h, l'usage en météo).
inline int trendDir(const EnvState& e) {
  if (!e.trendValid) return 0;
  return e.trend >= 1.0f ? 1 : e.trend <= -1.0f ? -1 : 0;
}
