# Upsilon sur ESP32-C3 — firmware COMPLET

Portage du **vrai firmware Upsilon 1.1.2** (pas une version allégée) sur ESP32-C3
(RISC-V 160 MHz, 320 Ko RAM, 4 Mo flash) : **Poincare + Kandinsky + Escher +
12 apps + Python/MicroPython + ulab**, avec un HAL Ion réécrit pour l'ESP32.

## État validé sur carte (COM5, ESP32-C3 rev v0.4)

- Boot en ~1 s, `ion_main` tourne, boucle d'événements à ~100 scans/s, heap stable.
- UI rendue : écran Home + navigation (862 push au boot, compteurs vérifiés).
- **Moteur exact Poincare : 11/11** (fractions, racines, puissances, trigo, identités).
- Stockage Ion : create/read/destroy OK (49 150 octets).
- Clavier série + bouton BOOT (= EXE), LED RGB, timers, RTC.
- Build : **RAM 67 % (220 Ko / 328 Ko), Flash 59 % (1,8 Mo / 3 Mo)**.

## Matériel requis

L'ESP32-C3 seul ne suffit pas pour *voir* la calculatrice (comme une vraie
NumWorks, le framebuffer vit dans la **GRAM de l'écran**, pas en RAM) :

- 1× ESP32-C3 (testé : DevKitM-1 / SuperMini, flash 4 Mo, USB natif).
- 1× écran TFT **ST7789 320×240 en SPI** (~5 €). Câblage :

| ST7789 | ESP32-C3 (GPIO) |
|--------|-----------------|
| MOSI (SDA) | 6 |
| SCLK (SCL) | 7 |
| CS | 10 |
| DC | 20 |
| RST | 21 |
| BL (rétroéclairage) | 5 |
| VCC | 3V3 |
| GND | GND |
| MISO | non connecté (lecture GRAM non supportée) |

Sans écran, tout reste pilotable/observable via le port série USB.

## Compiler et flasher

```powershell
python -m pip install platformio
python -m platformio run -d esp32c3 -t upload
```

La toolchain RISC-V + framework Arduino sont téléchargés automatiquement.
Flash effacé au préalable : `python -m esptool --chip esp32c3 --port COM5 erase-flash`
(pense-bête : l'upload PlatformIO reflashe bootloader + partitions + app).

## Interface web (écran + clavier dans le navigateur)

Branchez l'ESP32-C3 en USB, lancez puis ouvrez le navigateur :

```powershell
python esp32c3/web_screen.py --port COM5 --web 8000
# -> http://localhost:8000
```

Cliquez **« Connecter écran »** : le firmware streame chaque `pushRect`
vers le PC (protocole binaire sur le même port série : `STX TYPE LEN16
PAYLOAD CHK ETX`, octets spéciaux échappés, checksum XOR), la page
reconstruit le 320×240 en direct sur un canvas (SSE), et renvoie vos
touches (clavier physique + boutons : flèches, OK, EXE, chiffres, Home…).
Bouton **Resync** (`0x19`). Panneau console inclus.

**Performance (mesurée) :** synchro complète HD = **13 Ko en 0,15 s** ;
ouverture d'une app = **11 Ko en ~70 ms** ; temps de réaction transport
< 10 ms. Les images passent en **RLE** (`R`, repli brut `P`) : l'UI est
faite d'aplats + texte, donc ~12× moins de données qu'en RGB brut.

Détails : `0x1A` = stream ON (+ re-annonce dimensions + redraw), `0x18`
= OFF, `0x19` = resync, `0x16` = bascule 320×240 / 160×120 (SD pour
debug ultra-rapide), paquets `R` (RLE : `[count u16][hi][lo]…`), `P`
(brut) et `U` (rect uniforme). Coût nul quand le stream est coupé.
Scripts : `test_stream.py` (protocole + reconstruction), `test_web.py`
(bout-en-bout HTTP/SSE/touches).

## Réseau (WiFi / Bluetooth)

### Sur la calculatrice : Settings → WiFi (en 1ère ligne)
Dans l'app **Settings**, la **première entrée** est **WiFi**. Elle n'est **pas**
dans l'interface web (uniquement sur la calculatrice) :
1. À l'ouverture : « OK = scanner les reseaux WiFi ». Appuyez sur **OK**.
2. La liste s'affiche (signal en dBm, `[*]` = sécurisé). **Flèches** pour choisir,
   dernière ligne = **Rescanner**.
3. **OK** sur un réseau :
   - ouvert → connexion directe ;
   - sécurisé → ligne **« Mdp: »** en bas ; **tapez le mot de passe**
     (lettres, chiffres, symboles) ; les caractères s'affichent en **\*** au fur
     et à mesure ; **EXE** valide, **Backspace** corrige.
     Pour **afficher/masquer** le mot de passe : bouton **« Voir mdp »** de
     l'interface web (ou touche `v` sur un clavier physique, mais en saisie de
     texte le caractère `v` est saisi ; le bouton web est la méthode fiable).
4. Statut en haut (connexion, IP, échec). En quittant l'écran, le WiFi est coupé
   pour libérer la RAM.

Pendant la saisie du mot de passe, le port série transmet les caractères tels
quels (lettres incluses) au lieu des raccourcis clavier.

Implémentation : `apps/settings/sub_menu/network_controller.{h,cpp}` (ajouté
par le port, écran auto-dessiné) + API `ion/wifi.h` (`src/hal_esp32/hal_wifi.cpp`).
L'entrée « WiFi » est injectée en tête du menu Settings (patch dans
`sync_upsilon_sources.py`).

### En console série (préfixe 0x06 = marqueur commande)
```
wifi scan | wifi connect <ssid> <pass> | wifi status | wifi off
bt scan | bt off | help
apps | app | open <n>          (diagnostic)
```
La saisie de texte via le port série utilise `0x05` + texte + `\n`.

### Bluetooth — limite honnête
Le seul stack BLE du SDK précompilé est **Bluedroid**, qui réclame ~40 Ko de
heap *contigus*. Avec Upsilon complet (tâche ion + tas Poincaré + stockage +
pile WiFi) il ne reste pas assez : l'init fait `Malloc failed` puis plante
l'IDF. Le firmware répond donc proprement « BLE indisponible » au lieu de
crasher. Pour du BLE il faudrait un firmware plus léger (sans WiFi/Upsilon)
ou une puce avec PSRAM (ESP32-S3). **NimBLE** (3× plus léger) n'est pas dans
le SDK précompilé.

> Le WiFi (scan/connexion) est, lui, pleinement fonctionnel et testé.

#### Correctif ESP32-C3 (antenne / puissance TX)
De nombreux modules ESP32-C3 (SuperMini, C3-Mini, « super tiny »…) ont une
**adaptation d'antenne défectueuse** : à pleine puissance TX l'authentification
échoue systématiquement (`reason=2` AUTH_EXPIRE puis `202` AUTH_FAIL) alors que
le **scan** fonctionne parfaitement — et qu'un **autre** ESP32-C3 (ex. WLED) se
connecte très bien au même point d'accès. La solution documentée
([arduino-esp32#6767](https://github.com/espressif/arduino-esp32/issues/6767))
est de **baisser la puissance d'émission** après `WiFi.begin` :

```cpp
WiFi.begin(ssid, pass);
WiFi.setTxPower(WIFI_POWER_8_5dBm);   // 8.5 dBm ; essayer 11 / 15 si besoin
```

`hal_wifi.cpp` applique ce correctif : il essaie successivement
**8.5, 11, 15, puis 19.5 dBm** et s'arrête au premier palier qui s'authentifie.
Testé ici : connexion OK à **-61 dBm** au palier **8.5 dBm**.

#### Icône WiFi dans la barre de titre
Dès qu'une connexion WiFi est active, une **icône WiFi** apparaît dans la
**barre de titre, à gauche de la batterie** (`apps/wifi_status_view.{h,cpp}`,
sous-vue de `TitleBarView`). C'est un masque **anti-aliasé** (généré hors ligne)
dessiné pixel par pixel : le corps en blanc pur, la fine bordure mélangée au
fond pour lisser. Aucun asset binaire.

La connexion **reste active** en quittant l'écran Settings→WiFi : l'icône
persiste donc sur l'accueil et dans les autres applis. La déconnexion se fait en
se reconnectant à un autre réseau, ou au reboot.

> Le client web `web_screen.py` tolère les déconnexions brutales du navigateur
> (aucune trace `ConnectionAbortedError` dans la console).

## Dépannage

- **Écran noir / rien ne s'affiche** : au démarrage la carte affiche l'**écran
  de choix de langue** (onboarding). `web_screen.py` envoie quelques `Entrée`
  au lancement pour le passer automatiquement ; sinon appuyez sur **EXE**
  (bouton web, touche `Entrée` du clavier ou bouton BOOT) jusqu'à l'accueil.
- Le client web ouvre le port en **mode run** (`DTR=True, RTS=False`) pour ne
  pas tenir la carte en reset/download. Si l'écran reste noir après un flash
  manuel, débranche/rebranche l'USB.

## Utilisation (port série 115200, le même COM5)

Clavier : `0-9 . + - * / ^ ( )`, `ENTRÉE`/`=` = EXE, `ESPACE` = OK,
`ÉCHAP` = Back/Retour, flèches ANSI, `h` = Home, `a` = Alpha, `s` = Shift,
`x` = XNT, `v` = Var, `t` = Toolbox, `p` = π, `r` = √, `q` = carré,
`w` = Ans, `o` = OnOff, `!` = EE. Bouton **BOOT maintenu = EXE**.

Diagnostic (octets de contrôle) :
- `0x1D` : log verbeux des touches ON/OFF.
- `0x1E` : self-test Poincare (11 calculs exacts + layouts).
- `0x1C` : self-test stockage Ion.
- `0x1F` : stats display (compteurs push/pixels).

## Architecture

```
esp32c3/
  platformio.ini        build (partitions.csv : app 3 Mo, flash DIO 4 Mo)
  sync_upsilon_sources.py  miroir des sources depuis le build device-bootloader
                           (.o de référence) + patchs ESP32 (re-appliqués)
  lib/Upsilon/          VRAIES sources : poincare, kandinsky, escher, apps,
                        python, ion (headers + partagés), liba/libaxx bridge,
                        fichiers générés (i18n, palette, fonts, icônes)
  lib/Upsilon/library.json  flags : -Os, -fno-exceptions/rtti/unwind,
                        -fno-strict-aliasing, -fwrapv
  src/main.cpp          setup() + tâche FreeRTOS `ion` (64 Ko de pile)
  src/hal_esp32/        HAL Ion : console USB-Serial/JTAG, display ST7789 GRAM,
                        clavier série+BOOT, timing, stockage RAM 48 Ko,
                        backlight/batterie/LED NeoPixel/power/RTC/clipboard/
                        USB/versions/crc32/events, wrappers apps_container
                        (12 apps : HOME_DISPLAY_EXTERNALS, sans External::App),
                        self-tests Poincare + stockage
```

## Correctifs ESP32-C3 appliqués (refléter vers upstream si pertinent)

1. **`_BIG_ENDIAN` newlib** (le gros bug) : newlib définit *toujours*
   `_BIG_ENDIAN` (= 4321) même en little-endian. Les `#ifdef _BIG_ENDIAN`
   d'Upsilon prenaient donc la branche big-endian à tort sur RISC-V :
   swap des demi-mots du quotient dans `Integer::udiv` (toutes les divisions
   et puissances exactes fausses), union `ieee754.h` inversée, couleurs
   d'icônes swappées. Remplacé par `#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__`
   (macros GCC, toujours correctes) dans `poincare/src/integer.cpp`,
   `poincare/include/poincare/ieee754.h`, `escher/src/image_view.cpp`,
   `escher/src/icon_view.cpp`.
2. **`Integer(int)` ambigu** (RV32 ILP32 : `int32_t == long ≠ int`) :
   surcharges `Integer(int/unsigned)` via le constructeur 64 bits
   (`poincare/include/poincare/integer.h`, garde `#if defined(__riscv)`).
3. **Section linker `.static_storage`** (STM32) supprimée (`ion/.../storage.cpp`).
4. **Tas apps externes NWA 119 450 → 4 096 o** (`apps/home/app.h`) : ce sont
   des binaires ARM, inexécutables sur RISC-V.
5. **Stockage Ion 49 152 → 32 768 o** (`ion/include/ion/internal_storage.h`) :
   laisse la place à la pile WiFi (RAM limitée à 320 Ko). Volatile de toute
   façon sur cette cible.
6. `%.10g`/`%g` de la newlib ESP bloque (hang) : n'utiliser que `%f`.
7. Pile tâche `ion` 64 Ko (soft-float RISC-V = frames plus grosses qu'ARM
   hard-float). 32 Ko débordaient ; **48 Ko aussi** (stack overflow au
   chargement du menu principal) ; 64 Ko est la valeur stable.
7. **Console en FIFO direct (LL), pas via le driver IDF** : le driver
   `usb_serial_jtag_driver_install` différait l'émission de **~2 s** (son
   ring TX n'était pompé qu'au log suivant). On écrit directement dans le
   FIFO hardware comme `ets_printf` (prouvé immédiat) : réaction du port
   passée de 2 s à **< 10 ms** (`hal_console.h`).
8. **Compression RLE de l'image** (`hal_stream.cpp`) : l'UI étant des aplats
   + texte, ~12× moins de données (13 Ko vs 150 Ko par écran plein).

## Limitations honnêtes (v1)

- **Écran ST7789 requis** pour voir l'UI en vrai (pas de framebuffer RAM :
  153 Ko impossibles dans 320 Ko avec le firmware complet — comme la NumWorks
  qui utilise la GRAM du LCD). `pullRect` renvoie du noir (MISO non câblé).
  Sans écran, l'interface web USB affiche tout de même l'écran.
- **Stockage en RAM (32 Ko), volatil** : scripts et réglages perdus au reboot.
  Persistance flash (NVS/partition) = chantier suivant.
- **Bluetooth non disponible** avec Upsilon complet (Bluedroid trop gourmand,
  voir section Réseau) ; le **WiFi** fonctionne (scan/connexion/statut).
- Pas de deep-sleep réel (`suspend` = pause), pas d'USB NumWorks/DFU
  (`DFU()` redémarre), apps externes NWA (ARM) non exécutables, mode examen
  en RAM, pas de FPU (flottants ~2-5× plus lents, exact Poincare non affecté).
- Clavier physique (matrice GPIO) non câblé : pilotage série + BOOT pour
  l'instant. Piste suivante : matrice de touches GPIO + écran tactile.
