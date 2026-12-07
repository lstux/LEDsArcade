# LEDArcade

Firmware open source pour matrices de LEDs adressables (WS2812B et compatibles) sur ESP32 : horloge, effets d'ambiance, Tetris, et contrôle par boutons, télécommande infrarouge ou smartphone.

**Version 0.4.0 – horloge sauvegardée et mesures d'environnement.** Compilée et testée en logique sur PC, **pas encore testée sur du matériel réel**.

## Contenu de cette version

| Fonction | État |
| --- | --- |
| Horloge NTP, fuseau et heure d'été automatiques | ✅ grande police 5×7, petite 3×5, empilée ou défilante selon la matrice |
| Ambiance | ✅ Plasma, Fire, Starfield, Rain, Sand (rotation automatique en option) |
| Menu des jeux | ✅ seuls les jeux jouables avec les modules présents sont proposés |
| Tetris | ✅ score, niveaux, record, pause, pièce fantôme, pièce suivante, effacement animé |
| Labyrinthe (accéléromètre) | ✅ on penche la matrice pour guider la bille, minuterie, niveaux, record |
| Sable (accéléromètre) | ✅ jouet : le sable suit l'inclinaison, secousses, couleurs ; aussi en effet d'ambiance |
| Capteurs I2C | ✅ MPU-6050 (et MPU-6500/9250) détecté au démarrage, orientation et calibrage dans la WebApp |
| Horloge sauvegardée | ✅ DS3231 : l'heure tient sans Wi-Fi ni courant, recopiée à chaque synchronisation NTP |
| Température, humidité, pression | ✅ BMP180, BMP280, BME280, AHT20 : alternent avec la date sur l'horloge, tendance de la pression sur 3 h, carte dans la WebApp |
| Modes Clock / Ambient / Games | ✅ bascule auto horloge ↔ ambiance, retour après inactivité |
| Boutons physiques | ✅ anti-rebond, appui long, répétition, configurables |
| Télécommande IR | ✅ apprentissage depuis la WebApp, codes bruts acceptés |
| WebApp embarquée | ✅ manette tactile, réglages complets, sans Internet |
| Wi-Fi station + point d'accès de secours + portail captif | ✅ |
| mDNS `ledarcade.local` | ✅ (nom DHCP `ledarcade` aussi déclaré, pour les box en `.lan`) |
| Matrices multi-panneaux, rotation, miroirs | ✅ |
| Limitation de courant estimée | ✅ |
| Mises à jour sans fil | ✅ notification quotidienne, installation manuelle depuis le site du projet, envoi d'un `.bin`, PlatformIO, retour automatique en cas d'échec |
| Audio, Snake, Pong, ESP8266 | ⏳ prochaines versions |

## Câblage par défaut

Tout se modifie ensuite dans la WebApp (Réglages), sans recompiler.

| Élément | GPIO | Rôle |
| --- | --- | --- |
| Données de la matrice | 16 | 32×16 WS2812B, serpentin, première LED en haut à gauche, ordre GRB |
| Bouton 1 | 32 | Gauche (répétition) |
| Bouton 2 | 33 | Droite (répétition) |
| Bouton 3 | 25 | Rotation · appui long : mode suivant |
| Bouton 4 | 26 | Chute · appui long : pause |
| Récepteur IR (TSOP38238…) | 27 | Sortie du récepteur |
| I2C SDA / SCL (optionnel) | 21 / 22 | Accéléromètre MPU-6050 (ESP32-S3 : 8 / 9) |

Les boutons sont câblés entre le GPIO et la masse (pull-up interne). Les GPIO 34 à 39 n'ont pas de pull-up interne : il faut alors une résistance externe. Sur un module ESP32-WROVER, les GPIO 16 et 17 sont pris par la PSRAM : choisir une autre broche de données. Avec des LEDs alimentées en 5 V, un convertisseur de niveau 3,3 V → 5 V sur la ligne de données est recommandé, ainsi qu'une alimentation dimensionnée pour la limite de courant choisie (2 A par défaut).

## Flasher sans rien installer

Ouvrir la **page de flash** : <https://lstux.github.io/LEDsArcade/> (Chrome ou Edge sur ordinateur), brancher l'ESP32 en USB et cliquer sur **Installer**. La page est reconstruite à chaque modification de `main` par la pipeline `.github/workflows/pages.yml`.

Le **tutoriel complet** (câblage, Wi-Fi, réglage de la matrice, dépannage) est sur <https://lstux.github.io/LEDsArcade/tuto.html>, source : [`docs/TUTO.md`](docs/TUTO.md).

Les images complètes (bootloader, partitions, application) sont aussi jointes à chaque release GitHub ; à écrire à l'adresse **0x0**.

En ligne de commande : `esptool.py --chip esp32 write_flash 0x0 ledarcade-esp32-factory.bin   # ou --chip esp32s3`

## Capteurs optionnels

Tous les modules se branchent sur le même bus I2C. Un accéléromètre **MPU-6050** (module GY-521) se branche sur le bus I2C : VCC → 3,3 V, GND, SDA → GPIO 21, SCL → GPIO 22 (broches modifiables dans Réglages → Capteurs). Il est détecté au démarrage ou avec « Rechercher les modules ». Le menu des jeux propose alors Labyrinthe et Sable ; sans lui, ils sont masqués et le mode Jeux lance directement Tetris comme avant.

Dans Réglages → Capteurs, un point montre l'inclinaison en direct : ajuster l'orientation (échange et inversions des axes) pour qu'il suive la matrice, puis « Calibrer » en la posant dans sa position de repos. Avec un RTC DS3231 sur le même bus (aussi en 0x68), relier la broche AD0 du MPU-6050 au 3,3 V pour le passer en 0x69.

Les jeux déclarent les capacités qu'ils exigent (`needs()`, voir `core/Motion.h`) et ne lisent qu'un `MotionState` : ils restent testables sur PC sans matériel.

### Horloge et mesures

- **DS3231** (0x68) : au démarrage, l'heure du système est reprise du DS3231 s'il est à l'heure ; chaque synchronisation NTP ou réglage depuis la WebApp la réécrit. Sa puce donne aussi une température de secours.
- **BMP180, BMP280, BME280** (0x76/0x77) et **AHT20** (0x38) : lus toutes les 5 s sans bloquer la boucle. Température : AHT20 en priorité (le BME280 chauffe un peu), puis BME/BMP, puis DS3231 ; correction réglable. Humidité : AHT20 ou BME280. Pression ramenée au niveau de la mer selon l'altitude réglée.
- **Tendance** : un point toutes les 10 min, variation ramenée à 3 h dès 1 h d'historique ; flèche montante ou descendante à partir de 1 hPa / 3 h.
- Sur l'horloge, la ligne de la date alterne toutes les 4 s avec la température, l'humidité et la pression (désactivable : Réglages → Horloge).
- Les formules de compensation sont dans `sensors/EnvMath.cpp`, vérifiées sur PC avec les exemples des fiches techniques Bosch.

## Mises à jour sans fil

Même principe que BigFarm et HomePlanner. À chaque modification de `main`, la pipeline Pages publie pour chaque cible `flash/<esp32|esp32s3>/manifest.json` (version `X.Y.Z+numéro de compilation`, taille, md5) et `firmware.bin`.

- L'appareil lit son manifeste une fois par jour et **signale** une version plus récente (matrice, WebApp) ; l'installation se fait **à la demande** (Réglages → Système → Installer) : téléchargement HTTPS par l'appareil, md5 vérifié.
- Envoi d'un fichier depuis la WebApp, ou `pio run -e esp32dev-ota -t upload` (`--upload-port` pour une IP).
- Le nouveau firmware doit retrouver le réseau en moins de 3 min, sinon retour automatique à l'ancien (rollback du bootloader ESP-IDF).
- La première installation de la 0.2.0 se fait par USB (la 0.1.0 ne savait pas se mettre à jour).

Le numéro de version se change dans `firmware/platformio.ini` (`LEDARCADE_VERSION`) ; la pipeline ajoute `+<numéro de compilation>`, donc chaque fusion dans `main` est proposée comme mise à jour. Une compilation locale sans numéro se voit proposer la version publiée correspondante.

## Compiler avec PlatformIO

```bash
cd firmware
pio run -e esp32dev -t upload      # compile et flashe
pio device monitor                  # journal série (115200 bauds)
```

Le projet utilise la plateforme [pioarduino](https://github.com/pioarduino/platform-espressif32) (Arduino-ESP32 3.x) ; PlatformIO la télécharge automatiquement. La WebApp (`webapp/index.html`) est compressée et intégrée au firmware à chaque compilation.

## Première mise en route

1. Au premier démarrage, la matrice fait défiler `WIFI LEDArcade-XXXX 192.168.4.1`.
2. Se connecter à ce réseau Wi-Fi avec le téléphone : la page de configuration s'ouvre toute seule (sinon, aller sur `http://192.168.4.1`).
3. **Réglages → Matrice LED** : dimensions, broche, câblage. Le test **Coins** doit montrer un point rouge en haut à gauche avec une flèche vers la droite ; sinon ajuster « Première LED », « Serpentin » ou la rotation.
4. **Réglages → Wi-Fi** : choisir le réseau de la maison. L'appareil redémarre et affiche son adresse IP.
5. Ensuite : <http://ledarcade.local> (ou l'IP affichée, ou `http://ledarcade.lan` selon la box).

Le point d'accès revient tout seul si le Wi-Fi est introuvable pendant 20 s. Pour le forcer, **maintenir un bouton 2 s au démarrage**.

## Commandes

| Contexte | Gauche / Droite | Haut / Bas | Rotation | Chute | Appui long B3 |
| --- | --- | --- | --- | --- | --- |
| Horloge | passe en ambiance | luminosité | – | lance les jeux | mode suivant |
| Ambiance | effet précédent / suivant | vitesse | – | lance les jeux | mode suivant |
| Menu des jeux | jeu précédent / suivant | idem | lancer | lancer | mode suivant |
| Tetris | déplacer | rotation / descente rapide | tourner | chute directe | mode suivant |
| Labyrinthe | pencher (ou flèches) | pencher (ou flèches) | commencer | commencer | mode suivant |
| Sable | couleur | – | verser (maintenu) | vider / remplir | mode suivant |

Dans Tetris : **Retour** met en pause puis revient à l'écran titre ; depuis l'écran titre, **Retour** quitte le jeu.
Clavier dans la WebApp : flèches, Espace (chute), P (pause), Échap (retour), M (mode).

**Télécommande** : Réglages → Boutons et télécommande → « Apprendre » à côté d'une action, puis appuyer sur la touche. N'importe quelle télécommande infrarouge convient, même si son protocole est inconnu.

## API

API HTTP versionnée, utilisée par la WebApp :

| Méthode | Chemin | Rôle |
| --- | --- | --- |
| GET | `/api/v1/state` | état complet (mode, jeu, réseau, IR, système) |
| GET / POST | `/api/v1/config` | lire / modifier la configuration (fusion partielle JSON) |
| POST | `/api/v1/mode` | `{"mode":"clock"\|"ambient"\|"games"}` |
| POST | `/api/v1/game/start` | `{"id":"maze"}` lance un jeu (sans `id` : menu) |
| POST | `/api/v1/sensors/scan` | recherche des modules I2C |
| POST | `/api/v1/sensors/calibrate` | position actuelle = à plat (`{"reset":true}` : efface) |
| POST | `/api/v1/ir/learn` | `{"action":"LEFT"}` (ou `"NONE"` pour annuler) |
| POST | `/api/v1/ir/delete` | `{"index":0}` ou `{"all":true}` |
| GET | `/api/v1/wifi/scan` | recherche des réseaux |
| POST | `/api/v1/wifi` | `{"ssid":"…","pass":"…"}`, puis redémarrage |
| POST | `/api/v1/time` | `{"epoch":…}` règle l'heure sans Internet |
| POST | `/api/v1/test` | `{"pattern":"corners"\|"scan"\|"rgb"\|"grid"\|""}` |
| GET | `/api/v1/update` | état des mises à jour (aussi dans `state.upd`) |
| POST | `/api/v1/update/check`, `/api/v1/update/install` | vérifier, installer la version publiée |
| POST | `/api/v1/update/upload` | envoi d'un `firmware.bin` (multipart) |
| GET | `/api/v1/config/export` | sauvegarde JSON (sans les mots de passe) |
| POST | `/api/v1/system/reboot`, `/api/v1/system/reset` | redémarrage, réinitialisation |

WebSocket `/ws` : l'appareil pousse l'état toutes les 300 ms ; la WebApp envoie `kd LEFT` (appui), `kh LEFT` (maintien, toutes les 200 ms), `ku LEFT` (relâché). Sans nouvelles pendant 700 ms, la touche est relâchée automatiquement.

## Organisation

```
firmware/
  src/core/       configuration, persistance NVS, gestionnaire de modes, verrou partagé
  src/display/    framebuffer, mapping physique, polices
  src/input/      boutons, IR, entrées Web → événements normalisés
  src/apps/       horloge et moteur d'ambiance
  src/games/      Tetris, Labyrinthe, Sable (et sa simulation)
  src/sensors/    bus I2C : MPU-6050, DS3231, BMP180/BMP280/BME280, AHT20
  src/network/    Wi-Fi, point d'accès, portail captif, mDNS, API, WebSocket
  src/update/     mises à jour sans fil, comparaison de versions
  test/host/      tests de logique sur PC (./run.sh)
webapp/index.html WebApp (HTML/CSS/JS natif, ~10 Ko compressée)
```

Les jeux et les effets ne dépendent que du `Display`, des `InputEvent` et du `MotionState` : jamais du matériel.

## Tests

`firmware/test/host/run.sh` compile la logique indépendante du matériel (mapping, configuration, texte, horloge, effets, Tetris, modes) avec AddressSanitizer et UBSan, et la vérifie sur PC. Faire d'abord un `pio run` pour que PlatformIO télécharge ArduinoJson.

## Licence

GPL-3.0 – voir le fichier [LICENSE](LICENSE).
