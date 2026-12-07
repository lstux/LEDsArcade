# Tutoriel : de la matrice de LEDs au premier Tetris

Ce guide mène de zéro au premier jeu. Compter environ une heure, soudures comprises.

## 1. Ce qu'il faut

| Élément | Remarque |
| --- | --- |
| Carte **ESP32** (DevKit WROOM) ou **ESP32-S3** | Évitez le WROVER pour les premiers essais : il utilise les GPIO 16 et 17 pour la mémoire. |
| Matrice de **LEDs WS2812B** | Exemple : 32×16 en serpentin. Toute matrice adressable de même type convient. |
| Alimentation **5 V** | Prévoir environ 60 mA par LED à pleine luminosité. Par défaut le firmware limite à 2 A. |
| 4 **boutons** poussoirs (optionnel) | Entre le GPIO et la masse. |
| Récepteur **IR** type TSOP38238 (optionnel) | Plus n'importe quelle télécommande infrarouge. |
| Accéléromètre **MPU-6050** (optionnel) | Module GY-521. Débloque les jeux Labyrinthe et Sable. |
| Horloge **DS3231** (optionnel) | Garde l'heure sans Wi-Fi ni courant (pile CR2032). |
| Capteur **BMP280, BME280, BMP180** ou **AHT20** (optionnel) | Température, humidité, pression affichées avec l'heure. |
| Convertisseur de niveau 3,3 V → 5 V (conseillé) | Sur la ligne de données des LEDs. Une résistance de 330 Ω en série aide aussi. |

## 2. Câblage

Le firmware part de ces broches par défaut. Elles se changent ensuite dans la WebApp, sans recompiler.

| Élément | GPIO | Rôle |
| --- | --- | --- |
| Données de la matrice | 16 | Entrée DIN de la matrice |
| Bouton 1 | 32 | Gauche |
| Bouton 2 | 33 | Droite |
| Bouton 3 | 25 | Rotation (appui long : mode suivant) |
| Bouton 4 | 26 | Chute (appui long : pause) |
| Récepteur IR | 27 | Sortie du récepteur |
| Modules I2C, SDA / SCL | 21 / 22 | Tous en parallèle sur le même bus (ESP32-S3 : 8 / 9) ; VCC au 3,3 V |

**Points d'attention**

- Reliez les **masses** de l'alimentation, de l'ESP32 et de la matrice ensemble.
- Alimentez la matrice **directement** par l'alimentation 5 V, pas par la broche 5 V de l'ESP32.
- Chaque bouton va entre son GPIO et la masse : le firmware active la résistance de tirage interne.
- Les GPIO 34 à 39 n'ont **pas** de résistance de tirage interne : il faut ajouter une résistance externe de 10 kΩ vers 3,3 V.

## 3. Installer le firmware

1. Ouvrez la [page de flash](./) avec **Chrome ou Edge sur ordinateur**.
2. Branchez l'ESP32 en USB.
3. Cliquez sur **Installer**, choisissez le port série, puis confirmez.
4. Attendez la fin de l'écriture (environ une minute).

Si le port n'apparaît pas, installez le pilote USB-série de votre carte (CP210x ou CH340), essayez un autre câble (certains ne font que la charge), et maintenez le bouton **BOOT** de la carte pendant la connexion.

**Alternatives** : `esptool.py --chip esp32 write_flash 0x0 ledarcade-esp32-factory.bin` en ligne de commande, ou la compilation avec PlatformIO décrite dans le README du dépôt.

## 4. Premier démarrage et Wi-Fi

1. La matrice affiche en défilement `WIFI LEDArcade-XXXX 192.168.4.1`.
2. Avec votre téléphone, connectez-vous au réseau Wi-Fi **LEDArcade-XXXX**.
3. La page de configuration s'ouvre d'elle-même. Sinon, allez sur `http://192.168.4.1`.
4. Ouvrez **Réglages → Wi-Fi**, choisissez votre réseau et saisissez le mot de passe.
5. L'appareil redémarre et affiche son adresse IP.

Ensuite, la WebApp répond sur **`http://ledarcade.local`**. Selon votre box, essayez aussi `http://ledarcade.lan` ou l'adresse IP affichée. Sous Windows ancien ou Android, le `.local` ne marche pas toujours : utilisez alors l'IP.

Si le Wi-Fi est introuvable pendant 20 secondes, le point d'accès revient tout seul. Pour le forcer, **maintenez un bouton enfoncé pendant 2 secondes au démarrage**.

## 5. Régler la matrice

Dans **Réglages → Matrice LED** :

1. Indiquez la **broche de données**, la **largeur** et la **hauteur**.
2. Lancez le test **Coins** : un point rouge doit apparaître **en haut à gauche**, avec une flèche vers la droite.
3. Sinon, ajustez la **première LED** (coin de départ), le **serpentin** (oui/non), le sens **vertical**, la **rotation** ou les **miroirs** jusqu'à ce que le test soit correct.
4. Vérifiez avec les tests **Balayage**, **RGB** et **Grille**. Si les couleurs sont fausses, changez l'ordre des couleurs (GRB, RGB…).
5. Réglez la **limite de courant** selon votre alimentation.

Les réglages sont enregistrés automatiquement quelques secondes après la dernière modification.

## 6. Boutons et télécommande

Dans **Réglages → Boutons et télécommande** :

- Saisissez la broche de chaque bouton (ou -1 pour le désactiver).
- Pour la télécommande, indiquez la broche du récepteur, puis cliquez sur **Apprendre** à côté d'une action et appuyez sur la touche voulue. Tout protocole infrarouge est accepté, même inconnu.

## 7. Accéléromètre (optionnel)

1. Branchez le MPU-6050 : **VCC → 3,3 V**, **GND → masse**, **SDA → GPIO 21**, **SCL → GPIO 22**.
2. Dans **Réglages → Capteurs**, cliquez sur **Rechercher les modules** : « MPU-6050 en 0x68 » doit apparaître.
3. Penchez la matrice vers sa droite : le point vert doit aller à droite. Penchez-la vers son bas : il doit descendre. Sinon, cochez **Échanger X et Y**, **Inverser gauche / droite** ou **Inverser haut / bas**.
4. Posez la matrice dans sa position de repos (à plat sur une table, par exemple) et cliquez sur **Calibrer**.

Le menu des jeux propose alors **Labyrinthe** et **Sable**, et l'effet d'ambiance **Sand** suit l'inclinaison réelle de la matrice.

Si vous ajoutez plus tard un module d'horloge **DS3231**, il utilise la même adresse (0x68) : reliez la broche **AD0** du MPU-6050 au 3,3 V pour le passer en 0x69.

## 8. Horloge DS3231 et capteurs de mesure (optionnels)

Branchez-les en parallèle sur les mêmes broches SDA et SCL que l'accéléromètre (VCC au 3,3 V, GND, SDA, SCL), puis cliquez sur **Rechercher les modules** dans **Réglages → Capteurs**.

- **DS3231** : à la première synchronisation par Internet (ou avec « Régler l'heure depuis ce téléphone »), l'heure y est enregistrée. Ensuite, l'horloge est à l'heure dès le démarrage, même sans Wi-Fi. Avec aussi un MPU-6050 (même adresse 0x68), reliez la broche **AD0 du MPU-6050 au 3,3 V**.
- **BMP180, BMP280, BME280, AHT20** : l'horloge alterne la date avec la température, l'humidité et la pression. La flèche après la pression montre la tendance sur 3 heures : vers le haut (beau temps qui s'installe), vers le bas (dégradation), à plat (stable). Elle apparaît après une heure de mesures.
- Réglez votre **altitude** pour une pression comparable à celle de la météo, et une **correction de température** si le capteur est chauffé par l'électronique (placez-le de préférence loin de l'ESP32 et des LEDs).
- Les mesures s'affichent aussi en haut de l'accueil de la WebApp. Pour les retirer de l'horloge : **Réglages → Horloge**.

## 9. Jouer et naviguer

| Contexte | Gauche / Droite | Haut / Bas | Rotation | Chute |
| --- | --- | --- | --- | --- |
| Horloge | passe en ambiance | luminosité | – | lance les jeux |
| Ambiance | effet précédent / suivant | vitesse | – | lance les jeux |
| Menu des jeux | jeu précédent / suivant | jeu précédent / suivant | lancer | lancer |
| Tetris | déplacer | rotation / descente rapide | tourner | chute directe |
| Labyrinthe | pencher la matrice (ou flèches) | pencher (ou flèches) | commencer | commencer |
| Sable | couleur | – | verser (maintenu) | vider / remplir |

Avec un accéléromètre, le mode Jeux ouvre un **menu** : gauche/droite pour choisir, chute ou rotation pour lancer, Retour pour quitter. Sans accéléromètre, Tetris se lance directement. Dans la WebApp, l'onglet **Jouer** liste les jeux.

**Labyrinthe** : guidez la bille (blanche) jusqu'à la sortie (verte qui clignote) avant la fin du temps, affiché par la rangée du haut. Secouer la matrice lance une partie. **Sable** : penchez, secouez, versez du sable de couleur ; c'est un jouet, sans score.

Un appui long sur le bouton 3 change de mode. Dans Tetris, **Retour** met en pause, puis revient à l'écran titre. Sur le téléphone, l'onglet **Jouer** affiche une manette tactile ; au clavier : flèches, Espace, P, Échap, M.

## 10. Mettre à jour le firmware

Une fois installée par USB, la version 0.2.0 (ou plus récente) se met à jour **sans câble**.

- **Notification** : l'appareil consulte le site du projet une fois par jour (la première fois 90 secondes après le démarrage). Si une nouvelle version existe, la matrice l'annonce une fois en défilement (pas pendant une partie), un bandeau apparaît sur l'accueil de la WebApp et un point s'affiche sur l'onglet Réglages.
- **Installer** : Réglages → Système → Mise à jour du firmware → **Installer**. L'appareil télécharge lui-même le firmware en HTTPS, vérifie son empreinte (md5), affiche une barre de progression sur la matrice et redémarre. Rien ne s'installe sans votre accord.
- **Vérifier tout de suite** : bouton **Vérifier** au même endroit.
- **Depuis un fichier** : bouton **Envoyer un fichier .bin** (le fichier `ledarcade-esp32-app.bin` d'une release, ou le `firmware.bin` compilé par PlatformIO). Fonctionne aussi depuis le point d'accès, sans Internet.
- **Depuis PlatformIO** : `pio run -e esp32dev-ota -t upload` (ou `--upload-port 192.168.1.42`).

**Filet de sécurité** : après une mise à jour, le nouveau firmware doit retrouver le réseau (Wi-Fi de la maison, ou WebApp ouverte) dans les 3 minutes. Sinon, ou s'il plante avant, l'appareil revient tout seul à la version précédente et la WebApp le signale. Vos réglages sont conservés dans tous les cas.

À savoir : la mise à jour depuis le site exige une connexion Internet par le Wi-Fi de la maison. Le firmware n'est pas signé : l'appareil fait confiance au site GitHub Pages du projet (HTTPS + md5), comme n'importe quel appareil du réseau local peut lui envoyer un fichier.

## 11. Dépannage

| Symptôme | Piste |
| --- | --- |
| Rien ne s'allume | Vérifier les masses communes, l'alimentation 5 V, la broche de données et le sens DIN/DOUT de la matrice. |
| Les premières LEDs clignotent ou ont de mauvaises couleurs | Ajouter le convertisseur de niveau et la résistance série, vérifier l'ordre des couleurs. |
| L'image est tournée ou en miroir | Réglages → Matrice LED, test Coins, puis rotation, miroirs, serpentin. |
| Redémarrages en boucle quand la luminosité monte | Alimentation trop faible : baissez la limite de courant. |
| Mise à jour : « site injoignable » | Le Wi-Fi de la maison doit donner accès à Internet ; réessayer avec « Vérifier ». |
| Accéléromètre non détecté | Vérifier VCC (3,3 V), SDA/SCL non inversés et les broches dans Réglages → Capteurs, puis « Rechercher les modules ». |
| L'heure est fausse après une coupure | Pile du DS3231 vide ou absente : la remplacer, puis laisser l'horloge se synchroniser. |
| La température est trop haute | Capteur chauffé par l'ESP32 ou les LEDs : l'éloigner, ou régler la correction dans Réglages → Capteurs. |
| La bille part dans le mauvais sens | Réglages → Capteurs : échanger ou inverser les axes, puis Calibrer. |
| `ledarcade.local` introuvable | Utiliser l'adresse IP, ou le nom `.lan` de la box. |
| Un bouton ne répond pas | Éviter les GPIO 34 à 39 sans résistance externe, vérifier le câblage vers la masse. |
| Le téléphone n'ouvre pas la page du point d'accès | Désactiver les données mobiles, aller sur `http://192.168.4.1`. |

Pour un rapport de bug, joignez le **journal série** (115200 bauds : `pio device monitor`, ou le moniteur série de l'IDE Arduino) du démarrage, la carte utilisée et vos broches.

## 12. Aller plus loin

- Le code et l'API HTTP sont décrits dans le [README](https://github.com/lstux/LEDsArcade#readme).
- Contribuer : forkez le dépôt, lancez `firmware/test/host/run.sh` pour les tests de logique, puis ouvrez une pull request.
- Prochaines étapes prévues : Snake, Pong, audio, version allégée pour ESP8266.
