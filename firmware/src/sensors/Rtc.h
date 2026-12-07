#pragma once
// Horloge sauvegardée DS3231 (0x68) : garde l'heure sans Wi-Fi ni courant (pile).
// Au démarrage, l'heure du système est réglée depuis le DS3231 ; chaque synchronisation
// NTP ou réglage depuis la WebApp la réécrit dans le DS3231.
#include <Arduino.h>
#include <ArduinoJson.h>

namespace Rtc {
void reset();
// mpuAt68 : un MPU-6050 occupe déjà l'adresse 0x68 (conflit d'adresse).
void probe(const std::vector<uint8_t>& found, bool mpuAt68);
bool present();
// L'heure du système vient d'être réglée (NTP, WebApp) : à recopier dans le DS3231.
void timeSynced();
void poll(uint32_t now);
void status(JsonObject o);
}  // namespace Rtc
