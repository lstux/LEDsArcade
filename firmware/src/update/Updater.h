#pragma once
// Mises à jour du firmware (même principe que BigFarm et HomePlanner) :
// - depuis le site du projet : l'appareil lit flash/<cible>/manifest.json sur GitHub Pages une fois
//   par jour et signale une nouvelle version (WebApp + message sur la matrice) ; l'installation
//   reste manuelle (bouton « Installer » de la WebApp) : téléchargement HTTPS par l'appareil, md5 vérifié ;
// - depuis la WebApp : envoi d'un fichier firmware.bin ;
// - depuis PlatformIO : environnement « -ota » (envoie firmware.bin à la même adresse).
// Après une mise à jour, le nouveau firmware doit retrouver le réseau en moins de 3 min ;
// sinon, ou s'il plante avant, la puce revient toute seule au firmware précédent.
#include <Arduino.h>
#include <ArduinoJson.h>

#ifndef LEDARCADE_VERSION
#define LEDARCADE_VERSION "0.0.0"
#endif
#ifndef LEDARCADE_BUILD
#define LEDARCADE_BUILD 0
#endif
#ifndef LEDARCADE_TARGET
#define LEDARCADE_TARGET "esp32"
#endif
#ifndef LEDARCADE_UPDATE_BASE
#define LEDARCADE_UPDATE_BASE "https://lstux.github.io/LEDsArcade/flash/"
#endif

namespace Upd {

// Version complète du firmware en cours : « 0.2.0+57 » (ou « 0.2.0 » compilé hors pipeline).
const char* current();

// Au démarrage : constate un éventuel retour arrière et l'état du firmware (validé ou à l'essai).
void begin();
// Dans loop(), hors verrou : validation du nouveau firmware, vérification quotidienne,
// vérification ou installation demandées. Peut bloquer pendant un téléchargement.
void tick(uint32_t now, bool online);
// Le serveur Web a répondu à une requête : preuve que le nouveau firmware fonctionne.
void noteAlive();

void requestCheck();
void requestInstall();

// Mise à jour en cours (téléchargement ou envoi) et sa progression, en %.
bool busy();
uint8_t progress();
// Dessine l'écran de progression sur la matrice (boucle principale).
void drawProgress();

// Envoi d'un fichier depuis la WebApp (tâche du serveur Web). total : taille de la requête.
void uploadChunk(size_t total, size_t index, const uint8_t* data, size_t len, bool final);
// Résultat de l'envoi : vide si tout va bien, sinon l'erreur.
String uploadResult();

void status(JsonObject o);

}  // namespace Upd
