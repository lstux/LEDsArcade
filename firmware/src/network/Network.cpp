#include "Network.h"
#include <AsyncJson.h>
#include <AsyncTCP.h>
#include <DNSServer.h>
#include <ESPAsyncWebServer.h>
#include <ESPmDNS.h>
#include <WiFi.h>
#include <esp_sntp.h>
#include <sys/time.h>
#include "../core/ModeManager.h"
#include "../core/Runtime.h"
#include "../core/Storage.h"
#include "../display/Display.h"
#include "../input/InputManager.h"
#include "../sensors/Sensors.h"
#include "../update/Updater.h"
#include "webapp_gz.h"

namespace Net {

static AsyncWebServer server(80);
static AsyncWebSocket ws("/ws");
static DNSServer dns;

enum class WState { OFF, CONNECTING, STA };
static WState wstate = WState::OFF;
static bool ap = false;
static bool mdnsUp = false;
static uint32_t tConnect = 0, tLost = 0, tApIdle = 0, lastBroadcast = 0, lastCleanup = 0;
static String apName;
static const IPAddress AP_IP(192, 168, 4, 1);

bool apActive() { return ap; }
bool staConnected() { return WiFi.status() == WL_CONNECTED; }

String ip() {
  if (staConnected()) return WiFi.localIP().toString();
  if (ap) return WiFi.softAPIP().toString();
  return String();
}

String apSsid() { return apName; }

static void sendJson(AsyncWebServerRequest* req, JsonDocument& doc, int code = 200) {
  String out;
  serializeJson(doc, out);
  req->send(code, "application/json", out);
}

static void sendOk(AsyncWebServerRequest* req) { req->send(200, "application/json", "{\"ok\":true}"); }

static void sendErr(AsyncWebServerRequest* req, int code, const char* msg) {
  JsonDocument d;
  d["ok"] = false;
  d["error"] = msg;
  sendJson(req, d, code);
}

// ------------------------------------------------------------------ Wi-Fi
static void startMdns() {
  if (mdnsUp) MDNS.end();
  mdnsUp = MDNS.begin(rt.cfg.net.hostname.c_str());
  if (mdnsUp) {
    MDNS.addService("http", "tcp", 80);
    MDNS.addServiceTxt("http", "tcp", "app", "ledarcade");
  }
}

void applyHostname() {
  WiFi.setHostname(rt.cfg.net.hostname.c_str());
  startMdns();
}

void applyTime() {
  // Fuseau POSIX : l'heure d'été est appliquée automatiquement.
  configTzTime(rt.cfg.clock.tz.c_str(), rt.cfg.clock.ntp.c_str(), "time.google.com");
  // Chaque synchronisation NTP est recopiée dans le DS3231 (s'il est présent).
  sntp_set_time_sync_notification_cb([](struct timeval*) { Sensors::timeSynced(); });
}

static void startAp() {
  if (ap) return;
  WiFi.mode(WIFI_AP_STA);  // STA active aussi : permet le scan des réseaux
  WiFi.softAPConfig(AP_IP, AP_IP, IPAddress(255, 255, 255, 0));
  const String& pw = rt.cfg.net.apPass;
  WiFi.softAP(apName.c_str(), pw.length() >= 8 ? pw.c_str() : nullptr);
  dns.setErrorReplyCode(DNSReplyCode::NoError);
  dns.start(53, "*", AP_IP);  // portail captif : tous les noms -> l'appareil
  ap = true;
  tApIdle = millis();
  startMdns();
  Serial.printf("[net] point d'acces %s actif (%s)\n", apName.c_str(), AP_IP.toString().c_str());
  if (rt.modes) rt.modes->showMessage("WIFI " + apName + "  " + AP_IP.toString(), RGB(255, 140, 0), 2);
}

static void stopAp() {
  if (!ap) return;
  dns.stop();
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_STA);
  ap = false;
  Serial.println("[net] point d'acces arrete");
}

static void startSta() {
  if (!rt.cfg.net.ssid.length()) return;
  WiFi.begin(rt.cfg.net.ssid.c_str(), rt.cfg.net.pass.c_str());
  wstate = WState::CONNECTING;
  tConnect = millis();
}

static void onConnected() {
  wstate = WState::STA;
  Serial.printf("[net] connecte a %s, IP %s\n", WiFi.SSID().c_str(), WiFi.localIP().toString().c_str());
  startMdns();
  applyTime();
  if (rt.modes) rt.modes->showMessage(WiFi.localIP().toString(), RGB(0, 200, 120), 1);
}

// ------------------------------------------------------------------ état
static void buildState(JsonObject o) {
  o["t"] = "state";
  if (rt.modes) rt.modes->status(o);
  o["brightness"] = rt.cfg.display.brightness;
  o["speed"] = rt.cfg.ambient.speed;
  o["effectIndex"] = rt.cfg.ambient.effect;
  o["width"] = display.width();
  o["height"] = display.height();
  o["mA"] = display.estimatedCurrent();
  time_t t = time(nullptr);
  o["time"] = (uint32_t)t;
  o["timeValid"] = ClockApp::timeValid();
  JsonObject n = o["net"].to<JsonObject>();
  n["sta"] = staConnected();
  n["ssid"] = rt.cfg.net.ssid;
  n["ip"] = staConnected() ? WiFi.localIP().toString() : String();
  n["ap"] = ap;
  n["apSsid"] = apName;
  n["hostname"] = rt.cfg.net.hostname;
  n["rssi"] = staConnected() ? WiFi.RSSI() : 0;
  const IrStatus& ir = input.ir();
  JsonObject i = o["ir"].to<JsonObject>();
  i["enabled"] = ir.enabled;
  i["learning"] = ir.learning;
  i["learnKey"] = keyName(ir.learnKey);
  i["seq"] = ir.seq;
  i["learnedSeq"] = ir.learnedSeq;
  i["lastLearned"] = keyName(ir.lastLearned);
  i["lastValue"] = u64ToHex(ir.lastValue);
  i["lastProto"] = ir.lastProtoName;
  i["lastBits"] = ir.lastBits;
  JsonObject s = o["sys"].to<JsonObject>();
  s["version"] = Upd::current();
  s["uptime"] = millis() / 1000;
  s["heap"] = ESP.getFreeHeap();
  s["minHeap"] = ESP.getMinFreeHeap();
  s["frameMaxUs"] = rt.frameMaxUs;
  s["overruns"] = rt.frameOverruns;
  s["chip"] = ESP.getChipModel();
  s["leds"] = display.ledCount();
  Upd::status(o["upd"].to<JsonObject>());
  Sensors::status(o["sensors"].to<JsonObject>());
}

static bool parseBody(JsonVariant& json, JsonObject& out) {
  if (!json.is<JsonObject>()) return false;
  out = json.as<JsonObject>();
  return true;
}

static void addJsonRoute(const char* uri, std::function<void(AsyncWebServerRequest*, JsonObject)> fn) {
  auto* h = new AsyncCallbackJsonWebHandler(uri, [fn](AsyncWebServerRequest* req, JsonVariant& json) {
    JsonObject o;
    if (!parseBody(json, o)) return sendErr(req, 400, "JSON attendu");
    fn(req, o);
  });
  h->setMethod(HTTP_POST);
  h->setMaxContentLength(8192);
  server.addHandler(h);
}

// ------------------------------------------------------------------ WebSocket
static void onWs(AsyncWebSocket*, AsyncWebSocketClient* client, AwsEventType type, void* arg, uint8_t* data,
                 size_t len) {
  if (type == WS_EVT_CONNECT) Upd::noteAlive();
  if (type == WS_EVT_DISCONNECT) {
    input.postWebReleaseAll();
    return;
  }
  if (type != WS_EVT_DATA) return;
  AwsFrameInfo* info = (AwsFrameInfo*)arg;
  if (!info->final || info->index != 0 || info->len != len || info->opcode != WS_TEXT || len > 64) return;
  // Protocole compact : "kd LEFT" (appui), "kh LEFT" (maintien), "ku LEFT" (relâché).
  // Joueur 2 : "kd2 LEFT".
  char buf[65];
  memcpy(buf, data, len);
  buf[len] = 0;
  if (buf[0] != 'k' || len < 4) return;
  uint8_t phase = buf[1] == 'd' ? 0 : buf[1] == 'h' ? 1 : buf[1] == 'u' ? 2 : 255;
  if (phase == 255) return;
  uint8_t player = buf[2] == '2' ? 2 : 1;
  const char* name = strchr(buf, ' ');
  if (!name) return;
  input.postWeb(keyFromName(name + 1), phase, player);
}

// ------------------------------------------------------------------ routes
// Requête reçue par le point d'accès (et non par le réseau Wi-Fi de la maison) ?
static bool viaAp(AsyncWebServerRequest* req) {
  return ap && req->client() && req->client()->localIP() == AP_IP;
}

static bool isCaptiveRequest(AsyncWebServerRequest* req) {
  if (!viaAp(req)) return false;
  String host = req->host();
  if (host.length() == 0) return false;
  if (host == AP_IP.toString()) return false;
  if (host.equalsIgnoreCase(rt.cfg.net.hostname + ".local")) return false;
  if (staConnected() && host == WiFi.localIP().toString()) return false;
  return true;
}

static void redirectPortal(AsyncWebServerRequest* req) { req->redirect("http://" + AP_IP.toString() + "/"); }

static void serveApp(AsyncWebServerRequest* req) {
  if (isCaptiveRequest(req)) return redirectPortal(req);
  AsyncWebServerResponse* r = req->beginResponse(200, "text/html", WEBAPP_GZ, WEBAPP_GZ_LEN);
  r->addHeader("Content-Encoding", "gzip");
  r->addHeader("Cache-Control", "no-cache");
  req->send(r);
}

static void setupRoutes() {
  server.on("/", HTTP_GET, serveApp);
  server.on("/index.html", HTTP_GET, serveApp);
  for (const char* p : {"/generate_204", "/gen_204", "/hotspot-detect.html", "/connecttest.txt", "/ncsi.txt",
                        "/redirect", "/canonical.html"})
    server.on(p, HTTP_GET, [](AsyncWebServerRequest* req) {
      if (viaAp(req)) redirectPortal(req);
      else req->send(204);
    });

  server.on("/api/v1/state", HTTP_GET, [](AsyncWebServerRequest* req) {
    Upd::noteAlive();
    JsonDocument d;
    {
      Lock l;
      buildState(d.to<JsonObject>());
    }
    sendJson(req, d);
  });

  server.on("/api/v1/config", HTTP_GET, [](AsyncWebServerRequest* req) {
    JsonDocument d;
    {
      Lock l;
      rt.cfg.toJson(d.to<JsonObject>(), false);
    }
    sendJson(req, d);
  });

  addJsonRoute("/api/v1/config", [](AsyncWebServerRequest* req, JsonObject body) {
    uint32_t changed;
    {
      Lock l;
      changed = rt.cfg.mergeJson(body);
      rt.pendingChanges |= changed;
      if (changed) rt.markSave(millis());
    }
    JsonDocument d;
    d["ok"] = true;
    d["changed"] = changed;
    sendJson(req, d);
  });

  addJsonRoute("/api/v1/mode", [](AsyncWebServerRequest* req, JsonObject body) {
    Mode m;
    if (!modeFromName(String((const char*)(body["mode"] | "")), m)) return sendErr(req, 400, "mode inconnu");
    {
      Lock l;
      rt.modes->setMode(m);
    }
    sendOk(req);
  });

  // {"id":"maze"} lance ce jeu ; sans identifiant, ouvre le mode Jeux (menu).
  addJsonRoute("/api/v1/game/start", [](AsyncWebServerRequest* req, JsonObject body) {
    const char* id = body["id"] | "";
    bool ok = true;
    {
      Lock l;
      if (id[0]) ok = rt.modes->startGame(id);
      else if (rt.modes->mode() != Mode::GAMES) rt.modes->setMode(Mode::GAMES);
    }
    if (!ok) return sendErr(req, 400, "jeu inconnu ou capteur absent");
    sendOk(req);
  });

  // ---- capteurs
  addJsonRoute("/api/v1/sensors/scan", [](AsyncWebServerRequest* req, JsonObject) {
    Sensors::requestScan();
    sendOk(req);
  });
  // {"reset":true} efface le calibrage ; sinon, la position actuelle devient « à plat ».
  addJsonRoute("/api/v1/sensors/calibrate", [](AsyncWebServerRequest* req, JsonObject body) {
    Sensors::requestCalibrate(body["reset"] | false);
    sendOk(req);
  });

  addJsonRoute("/api/v1/ir/learn", [](AsyncWebServerRequest* req, JsonObject body) {
    Key k = keyFromName(body["action"] | "NONE");
    {
      Lock l;
      if (k == Key::NONE) input.cancelLearn();
      else input.startLearn(k);
    }
    sendOk(req);
  });

  addJsonRoute("/api/v1/ir/delete", [](AsyncWebServerRequest* req, JsonObject body) {
    {
      Lock l;
      auto& codes = rt.cfg.input.irCodes;
      if (body["all"] | false) codes.clear();
      else {
        int i = body["index"] | -1;
        if (i >= 0 && i < (int)codes.size()) codes.erase(codes.begin() + i);
      }
      rt.markSave(millis());
    }
    sendOk(req);
  });

  server.on("/api/v1/wifi/scan", HTTP_GET, [](AsyncWebServerRequest* req) {
    JsonDocument d;
    int n = WiFi.scanComplete();
    if (n == WIFI_SCAN_FAILED) {
      WiFi.scanNetworks(true);
      d["scanning"] = true;
    } else if (n == WIFI_SCAN_RUNNING) {
      d["scanning"] = true;
    } else {
      d["scanning"] = false;
      JsonArray a = d["networks"].to<JsonArray>();
      for (int i = 0; i < n && i < 30; i++) {
        JsonObject o = a.add<JsonObject>();
        o["ssid"] = WiFi.SSID(i);
        o["rssi"] = WiFi.RSSI(i);
        o["secure"] = WiFi.encryptionType(i) != WIFI_AUTH_OPEN;
      }
      WiFi.scanDelete();
    }
    sendJson(req, d);
  });

  addJsonRoute("/api/v1/wifi", [](AsyncWebServerRequest* req, JsonObject body) {
    const char* ssid = body["ssid"] | "";
    if (strlen(ssid) == 0 || strlen(ssid) > 32) return sendErr(req, 400, "SSID invalide");
    {
      Lock l;
      rt.cfg.net.ssid = ssid;
      if (!body["pass"].isNull()) rt.cfg.net.pass = (const char*)(body["pass"] | "");
      Storage::saveConfig(rt.cfg);
      rt.saveAt = 0;
      rt.rebootAt = millis() + 1500;
    }
    sendOk(req);
  });

  addJsonRoute("/api/v1/time", [](AsyncWebServerRequest* req, JsonObject body) {
    uint32_t epoch = body["epoch"] | 0;
    if (epoch < 1700000000UL) return sendErr(req, 400, "heure invalide");
    struct timeval tv = {(time_t)epoch, 0};
    settimeofday(&tv, nullptr);
    Sensors::timeSynced();
    sendOk(req);
  });

  addJsonRoute("/api/v1/test", [](AsyncWebServerRequest* req, JsonObject body) {
    {
      Lock l;
      rt.testPattern = (const char*)(body["pattern"] | "");
      rt.testUntil = millis() + 15000;
    }
    sendOk(req);
  });

  addJsonRoute("/api/v1/system/reboot", [](AsyncWebServerRequest* req, JsonObject) {
    {
      Lock l;
      rt.rebootAt = millis() + 800;
    }
    sendOk(req);
  });

  addJsonRoute("/api/v1/system/reset", [](AsyncWebServerRequest* req, JsonObject) {
    {
      Lock l;
      rt.factoryReset = true;
      rt.rebootAt = millis() + 800;
    }
    sendOk(req);
  });

  // Export : toute la configuration sauf le mot de passe Wi-Fi.
  server.on("/api/v1/config/export", HTTP_GET, [](AsyncWebServerRequest* req) {
    JsonDocument d;
    {
      Lock l;
      rt.cfg.toJson(d.to<JsonObject>(), true);
    }
    d["net"].remove("pass");
    d["net"].remove("apPass");
    String out;
    serializeJsonPretty(d, out);
    AsyncWebServerResponse* r = req->beginResponse(200, "application/json", out);
    r->addHeader("Content-Disposition", "attachment; filename=ledarcade-config.json");
    req->send(r);
  });

  server.on("/api/v1/info", HTTP_GET, [](AsyncWebServerRequest* req) {
    JsonDocument d;
    d["name"] = "LEDArcade";
    d["version"] = Upd::current();
    d["target"] = LEDARCADE_TARGET;
    d["api"] = 1;
    sendJson(req, d);
  });

  // ---- mises à jour du firmware
  server.on("/api/v1/update", HTTP_GET, [](AsyncWebServerRequest* req) {
    JsonDocument d;
    {
      Lock l;
      Upd::status(d.to<JsonObject>());
    }
    sendJson(req, d);
  });
  addJsonRoute("/api/v1/update/check", [](AsyncWebServerRequest* req, JsonObject) {
    Upd::requestCheck();
    sendOk(req);
  });
  addJsonRoute("/api/v1/update/install", [](AsyncWebServerRequest* req, JsonObject) {
    Upd::requestInstall();
    sendOk(req);
  });
  // Envoi d'un firmware.bin (formulaire multipart, champ quelconque). Utilisé aussi par PlatformIO.
  server.on(
      "/api/v1/update/upload", HTTP_POST,
      [](AsyncWebServerRequest* req) {
        String err = Upd::uploadResult();
        if (err.length()) return sendErr(req, 400, err.c_str());
        {
          Lock l;
          rt.rebootAt = millis() + 1500;
        }
        sendOk(req);
      },
      [](AsyncWebServerRequest* req, const String&, size_t index, uint8_t* data, size_t len, bool final) {
        Upd::uploadChunk(req->contentLength(), index, data, len, final);
      });

  server.onNotFound([](AsyncWebServerRequest* req) {
    if (isCaptiveRequest(req) || (viaAp(req) && req->method() == HTTP_GET && !req->url().startsWith("/api/")))
      return redirectPortal(req);
    req->send(404, "text/plain", "Not found");
  });

  ws.onEvent(onWs);
  server.addHandler(&ws);
  server.begin();
}

void pushState() {
  if (ws.count() == 0 || !ws.availableForWriteAll()) return;
  JsonDocument d;
  {
    Lock l;
    buildState(d.to<JsonObject>());
  }
  String out;
  serializeJson(d, out);
  ws.textAll(out);
}

// ------------------------------------------------------------------ cycle
void begin(bool forceAp) {
  uint8_t mac[6];
  WiFi.macAddress(mac);
  char suffix[8];
  snprintf(suffix, sizeof suffix, "%02X%02X", mac[4], mac[5]);
  apName = String("LEDArcade-") + suffix;

  WiFi.persistent(false);
  WiFi.setAutoReconnect(true);
  WiFi.setHostname(rt.cfg.net.hostname.c_str());
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);  // latence WebSocket plus faible

  applyTime();
  setupRoutes();

  if (forceAp || rt.cfg.net.ssid.length() == 0) {
    startAp();
    if (!forceAp) return;
  }
  if (rt.cfg.net.ssid.length()) startSta();
}

void loop(uint32_t now) {
  if (ap) dns.processNextRequest();

  const bool conn = staConnected();
  if (wstate == WState::CONNECTING && conn) onConnected();
  if (wstate == WState::STA && !conn) {
    wstate = WState::CONNECTING;  // la reconnexion automatique prend le relais
    tConnect = now;
    tLost = now;
  }
  // Échec de connexion : point d'accès de secours, la station continue d'essayer.
  if (wstate == WState::CONNECTING && !ap && now - tConnect > 20000) startAp();
  if (wstate == WState::CONNECTING && ap && now - tConnect > 60000 && WiFi.softAPgetStationNum() == 0) {
    WiFi.disconnect();
    startSta();
  }
  // Station revenue et personne sur le point d'accès depuis 2 min : on le coupe.
  if (ap && conn && wstate == WState::STA) {
    if (WiFi.softAPgetStationNum() > 0) tApIdle = now;
    else if (now - tApIdle > 120000) stopAp();
  }

  if (now - lastCleanup > 1000) {
    lastCleanup = now;
    ws.cleanupClients(4);
  }
  if (ws.count() > 0 && now - lastBroadcast > 300) {
    lastBroadcast = now;
    pushState();
  }
}

}  // namespace Net
