#pragma once
// Capteurs d'environnement I2C : BMP180, BMP280, BME280 (0x76/0x77) et AHT20 (0x38).
// Lus toutes les 5 s sans bloquer la boucle (machines à états).
#include <Arduino.h>
#include <ArduinoJson.h>
#include "../core/Config.h"
#include "../core/Env.h"

namespace Env {
void reset();
// found : adresses qui répondent sur le bus.
void probe(const std::vector<uint8_t>& found);
// Température de secours (puce du DS3231), °C ; NAN si absente.
void setFallbackTemp(float c);
void poll(uint32_t now, const Config& cfg);
const EnvState& state();
void status(JsonObject o);
}  // namespace Env
