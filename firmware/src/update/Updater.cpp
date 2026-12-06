#include "Updater.h"

#include <HTTPClient.h>
#include <NetworkClientSecure.h>
#include <Preferences.h>
#include <Update.h>
#include <esp_ota_ops.h>

#include "../core/ModeManager.h"
#include "../core/Runtime.h"
#include "../display/Display.h"
#include "../network/Network.h"
#include "Version.h"

#define STR2(x) #x
#define STR(x) STR2(x)

// Le cœur Arduino valide un nouveau firmware dès son démarrage ; on préfère attendre
// qu'il ait retrouvé le réseau (voir tick()).
extern "C" bool verifyRollbackLater() { return true; }

namespace Upd {

namespace {
constexpr uint32_t kFirstCheckMs = 90000;             // 90 s après le démarrage
constexpr uint32_t kCheckEveryMs = 24UL * 3600 * 1000;  // puis une fois par jour
constexpr uint32_t kRetryMs = 3600000;                // en cas d'échec, nouvel essai dans 1 h
constexpr uint32_t kValidAfterMs = 30000, kGiveUpMs = 180000;
constexpr int kMinSize = 100000;

const String kCurrent = LEDARCADE_BUILD ? String(LEDARCADE_VERSION "+") + STR(LEDARCADE_BUILD)
                                        : String(LEDARCADE_VERSION);

enum class Phase : uint8_t { IDLE, CHECKING, DOWNLOADING, UPLOADING };

// Lu par le serveur Web sous Lock, modifié par la boucle sous Lock.
String latest, md5, error, rolledBack, notified;
int size = 0;
bool newer = false, pending = false;
uint32_t checkedAt = 0, lastTry = 0;
bool checkedOnce = false;

volatile Phase phase = Phase::IDLE;
volatile uint8_t pct = 0;
volatile bool wantCheck = false, wantInstall = false, alive = false;

// Envoi depuis la WebApp (tâche du serveur Web).
String upError;
bool upStarted = false;
volatile uint32_t upLast = 0;  // millis() du dernier morceau reçu

String url(const char* file) { return String(LEDARCADE_UPDATE_BASE LEDARCADE_TARGET "/") + file; }

bool runningPending() {
  esp_ota_img_states_t state;
  const esp_partition_t* running = esp_ota_get_running_partition();
  return running && esp_ota_get_state_partition(running, &state) == ESP_OK &&
         state == ESP_OTA_IMG_PENDING_VERIFY;
}

void remember(const char* key, const String& value) {
  Preferences p;
  p.begin("upd", false);
  if (value.length()) p.putString(key, value);
  else p.remove(key);
  p.end();
}

void setError(const String& e) {
  Lock l;
  error = e;
}

// GET en HTTPS ; certificats racine de Mozilla fournis par le framework.
bool open(HTTPClient& http, NetworkClientSecure& tls, const String& address, int& code) {
  tls.useBuiltinCACertBundle();
  http.setConnectTimeout(8000);
  http.setTimeout(15000);
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  if (!http.begin(tls, address)) return false;
  http.setUserAgent("LEDArcade/" LEDARCADE_VERSION);
  code = http.GET();
  return code == 200;
}

void showNow() {
  drawProgress();
  display.show();
}

void onProgress(size_t done, size_t total) {
  const uint8_t p = total ? (uint8_t)(done * 100 / total) : 0;
  if (p == pct) return;
  pct = p;
  showNow();
  if (p % 5 == 0) Net::pushState();
}

bool check() {
  phase = Phase::CHECKING;
  NetworkClientSecure tls;
  HTTPClient http;
  int code = 0;
  bool ok = open(http, tls, url("manifest.json"), code);
  String body;
  if (ok) body = http.getString();
  http.end();
  phase = Phase::IDLE;
  if (!ok) {
    setError(code > 0 ? String("manifeste : HTTP ") + code : String("site injoignable"));
    Serial.printf("[maj] lecture du manifeste impossible (%d)\n", code);
    return false;
  }
  JsonDocument doc;
  if (deserializeJson(doc, body) || !(doc["version"] | "")[0]) {
    setError("manifeste illisible");
    return false;
  }
  {
    Lock l;
    latest = (const char*)doc["version"];
    md5 = (const char*)(doc["ota"]["md5"] | "");
    size = doc["ota"]["size"] | 0;
    newer = versionNewer(latest.c_str(), kCurrent.c_str());
    checkedAt = millis() ? millis() : 1;
    error = "";
  }
  Serial.printf("[maj] version publiée %s (installée %s)%s\n", latest.c_str(), kCurrent.c_str(),
                newer ? " : mise à jour disponible" : "");
  return true;
}

void install() {
  if (!check()) return;
  if (!newer) {
    setError("déjà à jour");
    return;
  }
  Serial.printf("[maj] installation de %s\n", latest.c_str());
  phase = Phase::DOWNLOADING;
  pct = 0;
  showNow();
  Net::pushState();
  NetworkClientSecure tls;
  HTTPClient http;
  int code = 0;
  String err;
  if (!open(http, tls, url("firmware.bin"), code)) {
    err = String("téléchargement : HTTP ") + code;
  } else {
    const int length = http.getSize();
    if (length < kMinSize || (size && length != size)) err = "taille inattendue";
    else if (!Update.begin(length)) err = "pas de place pour le firmware";
    else {
      if (md5.length() == 32) Update.setMD5(md5.c_str());
      Update.onProgress(onProgress);
      const size_t written = Update.writeStream(*http.getStreamPtr());
      if (written != (size_t)length || !Update.end()) {
        err = String("écriture : ") + Update.errorString();
        Update.abort();
      }
    }
  }
  http.end();
  if (err.length()) {
    phase = Phase::IDLE;
    setError(err);
    Serial.printf("[maj] échec : %s\n", err.c_str());
    Lock l;
    if (rt.modes) rt.modes->showMessage("ECHEC MAJ", RGB(255, 40, 40), 1);
    return;
  }
  remember("try", latest);  // au prochain démarrage, on saura si elle a tenu
  Serial.println("[maj] terminé, redémarrage");
  pct = 100;
  showNow();
  Net::pushState();
  Lock l;
  rt.rebootAt = millis() + 500;
}

// Message sur la matrice, une fois par version et par démarrage, hors partie en cours.
void notify() {
  Lock l;
  if (!newer || latest == notified || latest == rolledBack || !rt.modes) return;
  if (rt.modes->mode() == Mode::GAMES) return;  // on attendra la fin du jeu
  notified = latest;
  rt.modes->showMessage("MISE A JOUR " + latest + " DISPONIBLE", RGB(0, 200, 255), 1);
}
}  // namespace

const char* current() { return kCurrent.c_str(); }

void begin() {
  Preferences p;
  p.begin("upd", true);
  const String tried = p.getString("try", "");
  rolledBack = p.getString("bad", "");
  p.end();
  pending = runningPending();
  if (tried.length() && !pending && versionNewer(tried.c_str(), kCurrent.c_str())) {
    // La tentative précédente n'a pas tenu : la puce est revenue sur ce firmware.
    Serial.printf("[maj] %s n'a pas démarré correctement : retour à %s\n", tried.c_str(), kCurrent.c_str());
    rolledBack = tried;
    error = "retour à la version précédente";
    remember("bad", tried);
  }
  if (tried.length() && !pending) remember("try", "");
  if (pending) Serial.println("[maj] nouveau firmware à l'essai : validation dès que le réseau répond");
}

void tick(uint32_t now, bool online) {
  if (pending) {
    // Sans réseau configuré, impossible de mieux vérifier : on garde après 30 s.
    bool noSsid;
    {
      Lock l;
      noSsid = rt.cfg.net.ssid.length() == 0;
    }
    const bool ok = online || alive || noSsid;
    if (ok && now > kValidAfterMs) {
      esp_ota_mark_app_valid_cancel_rollback();
      remember("try", "");
      Lock l;
      pending = false;
      if (rolledBack == kCurrent) {
        rolledBack = "";
        remember("bad", "");
      }
      Serial.println("[maj] nouveau firmware validé");
    } else if (now > kGiveUpMs) {
      Serial.println("[maj] pas de réseau avec le nouveau firmware : retour à la version précédente");
      esp_ota_mark_app_invalid_rollback_and_reboot();
    }
    return;  // ni vérification ni installation tant que ce firmware n'est pas validé
  }
  if (phase == Phase::UPLOADING) {
    // Envoi interrompu (navigateur fermé…) : on abandonne au bout de 20 s sans nouvelles.
    if (pct < 100 && now - upLast > 20000) {
      Serial.println("[maj] envoi interrompu");
      Update.abort();
      upStarted = false;
      phase = Phase::IDLE;
      setError("envoi interrompu");
    }
    return;
  }
  if (!online) {
    if (wantCheck || wantInstall) setError("pas de connexion au Wi-Fi de la maison");
    wantCheck = false;
    wantInstall = false;
    return;
  }
  if (wantInstall) {
    wantInstall = false;
    wantCheck = false;
    install();
    return;
  }
  const bool due = wantCheck || (!checkedOnce ? now > kFirstCheckMs : now - checkedAt > kCheckEveryMs);
  if (due && (wantCheck || !lastTry || now - lastTry > kRetryMs)) {
    wantCheck = false;
    lastTry = now ? now : 1;
    checkedOnce = true;
    check();
  }
  notify();
}

void noteAlive() { alive = true; }
void requestCheck() { wantCheck = true; }
void requestInstall() { wantInstall = true; }
bool busy() { return phase == Phase::DOWNLOADING || phase == Phase::UPLOADING; }
uint8_t progress() { return pct; }

void drawProgress() {
  const int W = display.width(), H = display.height();
  display.setBrightness(max<uint8_t>(rt.cfg.display.brightness, 20));
  display.clear();
  const char* label = "MAJ";
  display.drawText((W - Display::textWidth(label)) / 2, H >= 12 ? H / 2 - 6 : 0, label, RGB(0, 160, 255));
  const int y = H - 3, w = W - 4;
  display.drawRect(1, y - 1, W - 2, 3, RGB(40, 40, 40));
  display.fillRect(2, y, (w * pct) / 100, 1, RGB(0, 220, 120));
}

void uploadChunk(size_t total, size_t index, const uint8_t* data, size_t len, bool final) {
  upLast = millis();
  if (index == 0) {
    upError = "";
    upStarted = false;
    if (phase != Phase::IDLE || pending) {
      upError = pending ? "nouveau firmware pas encore validé" : "mise à jour déjà en cours";
      return;
    }
    phase = Phase::UPLOADING;
    pct = 0;
    if (!Update.begin(UPDATE_SIZE_UNKNOWN)) {
      upError = String("début : ") + Update.errorString();
      phase = Phase::IDLE;
      return;
    }
    upStarted = true;
    Serial.println("[maj] réception d'un firmware depuis la WebApp");
  }
  if (!upStarted || upError.length()) return;
  if (Update.write(const_cast<uint8_t*>(data), len) != len) {
    upError = String("écriture : ") + Update.errorString();
    Update.abort();
    upStarted = false;
    phase = Phase::IDLE;
    return;
  }
  if (total) pct = (uint8_t)min<size_t>(99, (index + len) * 100 / total);
  if (final) {
    if (!Update.end(true)) {
      upError = String("fin : ") + Update.errorString();
      phase = Phase::IDLE;
    } else {
      pct = 100;
      remember("try", "");  // version inconnue : pas de suivi du retour arrière par numéro
      Serial.println("[maj] firmware reçu, redémarrage");
    }
    upStarted = false;
  }
}

String uploadResult() {
  if (upError.length()) return upError;
  if (phase == Phase::UPLOADING && pct == 100) return "";
  if (phase == Phase::UPLOADING) {
    Update.abort();
    phase = Phase::IDLE;
  }
  return "fichier incomplet";
}

void status(JsonObject o) {
  o["current"] = kCurrent;
  o["target"] = LEDARCADE_TARGET;
  if (latest.length()) o["latest"] = latest;
  o["available"] = newer;
  if (checkedAt) o["checkedAgo"] = (millis() - checkedAt) / 1000;
  if (error.length()) o["error"] = error;
  if (rolledBack.length()) o["rolledBack"] = rolledBack;
  o["pending"] = pending;
  o["checking"] = phase == Phase::CHECKING || wantCheck;
  o["busy"] = busy() || wantInstall;
  o["progress"] = pct;
}

}  // namespace Upd
