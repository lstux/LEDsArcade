#pragma once
// Capteurs optionnels sur bus I2C. Détectés au démarrage (ou à la demande depuis la WebApp) :
// les jeux qui en ont besoin ne sont proposés que si le module est présent.
// Modules reconnus : MPU-6050 (et compatibles MPU-6500/9250) en 0x68 ou 0x69, RTC DS3231 (0x68),
// BMP180, BMP280, BME280 (0x76/0x77), AHT20 (0x38).
// Avec un RTC DS3231 (aussi en 0x68), relier AD0 du MPU-6050 au 3,3 V pour le passer en 0x69.
#include <Arduino.h>
#include <ArduinoJson.h>
#include "../core/Config.h"
#include "../core/Env.h"
#include "../core/Motion.h"

namespace Sensors {

// (Re)démarre le bus et cherche les modules. À appeler au démarrage et quand le câblage change.
void begin(const Config& cfg);
// Configuration modifiée : relance le bus seulement si l'activation ou les broches ont changé.
void reconfigure(const Config& cfg);
// Dans la boucle principale, sous Lock : lecture (~100 Hz), recherche ou calibrage demandés.
void poll(uint32_t now, Config& cfg);
const MotionState& motion();
const EnvState& env();
// L'heure du système vient d'être réglée (NTP, WebApp) : recopiée dans le DS3231 s'il est présent.
void timeSynced();
uint32_t caps();

// Demandes venues de la WebApp (traitées au prochain poll()).
void requestScan();
void requestCalibrate(bool reset);
// Vrai (une fois) si le calibrage a modifié la configuration : à sauvegarder.
bool consumeConfigChanged();

void status(JsonObject o);

}  // namespace Sensors
