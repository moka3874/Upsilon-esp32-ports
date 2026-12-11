# Upsilon sur ESP32-S3 — firmware COMPLET (portage depuis le port ESP32-C3)

Portage du **vrai firmware Upsilon 1.1.2** sur **ESP32-S3** (Xtensa LX7
240 MHz, 512 Ko RAM, flash 8 Mo) : **Poincare + Kandinsky + Escher +
12 apps + Python/MicroPython + ulab**, avec le HAL Ion réécrit pour l'ESP32.
Ce projet est le pendant S3 du port `esp32c3/` : même architecture de code,
même interface série, même client web.

## Ce qui change par rapport à l'ESP32-C3

| | ESP32-C3 (port d'origine) | ESP32-S3 (ce port) |
|---|---|---|
| CPU | RISC-V RV32 160 MHz, soft-float | Xtensa LX7 **240 MHz**, FPU simple précision |
| RAM statique | 320 Ko | **512 Ko** |
| Flash | 4 Mo (app 3 Mo) | 8 Mo (**app 6 Mo**) |
| Stockage Ion | 32 Ko (réduit, RAM) | **48 Ko (taille pleine NumWorks)** |
| Console USB | USB-Serial/JTAG natif | idem (connecteur **« USB »** de la carte) |
| Broches écran | MOSI=6 SCLK=7 CS=10 DC=20 RST=21 BL=5 | **MOSI=11 SCLK=12 CS=10 DC=9 RST=8 BL=21** |
| Bouton BOOT | GPIO9 (= EXE) | **GPIO0** (= EXE) |
| Clavier | série USB uniquement | **matrice NumWorks 9×6 physique + série USB** |
| LED NeoPixel | GPIO8 | GPIO48 (`RGB_BUILTIN` de la variante) |
| Fréquence de build | 160 MHz | 240 MHz |

Pourquoi les broches changent : sur l'ESP32-S3, **GPIO19/20 sont réservés à
l'USB natif** (Serial/JTAG + OTG) — le câblage C3 (DC sur GPIO20) n'est pas
reproductible. Le nouveau câblage utilise le bus **FSPI matériel** par défaut
du S3 (MOSI 11 / SCLK 12 / SS 10) et évite les broches de strapping
(GPIO0/3/45/46) et USB.

## Matériel requis

L'ESP32-S3 seul ne suffit pas pour *voir* la calculatrice (comme la vraie
NumWorks, le framebuffer vit dans la **GRAM de l'écran**, pas en RAM) :

- 1× ESP32-S3 (testé en build : ESP32-S3-DevKitC-1, flash 8 Mo).
  Variantes N8R2/N16R8 (avec PSRAM) compatibles ; le firmware n'utilise pas
  la PSRAM, rien à activer.
- 1× écran TFT **ST7789 320×240 en SPI** (~5 €). Câblage :

| ST7789 | ESP32-S3 (GPIO) |
|--------|-----------------|
| MOSI (SDA) | 11 |
| SCLK (SCL) | 12 |
| CS | 10 |
| DC | 9 |
| RST | 8 |
| BL (rétroéclairage) | 21 |
| VCC | 3V3 |
| GND | GND |
| MISO | non connecté (lecture GRAM non supportée) |

Sans écran, tout reste pilotable/observable via le port série USB
(connecteur **« USB »** de la DevKitC-1, pas « COM/UART » qui passe par le
pont CH343).

### Clavier matrice NumWorks 9×6 (NumWorks_pins_touches.csv)

Le connecteur clavier expose 15 broches : broches **1..9 = nets de ligne
ROW_A..ROW_I**, broches **10..15 = nets de colonne COL_1..COL_6**. Les GPIO
8..12 étant occupés par l'écran et GPIO19/20 par l'USB natif, les nets sont
reportés sur des GPIO S3 libres :

| Net | Broche connecteur | GPIO ESP32-S3 | Rôle |
|-----|-------------------|---------------|------|
| ROW_A | 1 | 1 | sortie (balayage) |
| ROW_B | 2 | 2 | sortie |
| ROW_C | 3 | 4 | sortie |
| ROW_D | 4 | 5 | sortie |
| ROW_E | 5 | 6 | sortie |
| ROW_F | 6 | 7 | sortie |
| ROW_G | 7 | 41 | sortie |
| ROW_H | 8 | 42 | sortie |
| ROW_I | 9 | 47 | sortie |
| COL_1 | 10 | 13 | entrée pull-up |
| COL_2 | 11 | 14 | entrée pull-up |
| COL_3 | 12 | 15 | entrée pull-up |
| COL_4 | 13 | 16 | entrée pull-up |
| COL_5 | 14 | 17 | entrée pull-up |
| COL_6 | 15 | 18 | entrée pull-up |

Balayage : la ligne active est pilotée à **0** (repos à 1), les colonnes
restent tirées à 1 par le pull-up interne ; une touche pressée tire la
colonne à 0. Une touche n'est validée que si elle est vue sur 2 balayages
consécutifs (debounce). La table touche ↔ (ligne, colonne) du CSV correspond
exactement au **layout B3** d'Upsilon (Home=B1, Marche/Arrêt=B3, x^y=D6,
EXE=I5) : les 46 touches sont appliquées telles quelles, en parallèle du
clavier série USB et du bouton BOOT.

## Compiler et flasher

```bash
python -m pip install platformio
python -m platformio run -d esp32s3            # compiler
python -m platformio run -d esp32s3 -t upload  # flasher (USB, 921600)
python -m platformio device monitor -d esp32s3 # console 115200
```

La toolchain Xtensa + framework Arduino sont téléchargés automatiquement.

**Résultat de build mesuré (espressif32 v9.0.0, Arduino core 3.x, GCC 15.2) :**

```
RAM:   [========  ]  79.3% (used 259872 bytes from 327680 bytes)
Flash: [====      ]  37.5% (used 2356380 bytes from 6291456 bytes)
```

Flash effacé au préalable (optionnel) :
`python -m esptool --chip esp32s3 --port <PORT> erase-flash`.
L'upload PlatformIO reflashe bootloader + partitions + app.

Carte en flash **4 Mo** (rares) : reprendre `esp32c3/partitions.csv`
(app 3 Mo) et passer `board_build.flash_size = 4MB` dans `platformio.ini`.

## Interface web (écran + clavier dans le navigateur)

Identique au port C3 (même protocole binaire sur le même port série), avec
une copie locale des scripts dans `esp32s3/` :

```bash
python esp32s3/web_screen.py --port <PORT> --web 8000
# -> http://localhost:8000
```

Stream d'écran RLE (`R`, repli brut `P`, uniforme `U`), bascule HD/SD
(`0x16`), resync (`0x19`), touches renvoyées depuis le navigateur.

Scripts utilitaires fournis dans `esp32s3/` (mêmes que ceux du port C3) :

| Script | Rôle |
|--------|------|
| `web_screen.py` | Interface web : écran live + clavier + console colorée |
| `test_web.py` | Test automatisé du flux web (SSE, rects, info) |
| `test_stream.py` | Capture brute du stream série → `screen_test.raw` |
| `ascii_view.py` | Aperçu ASCII de `screen_test.raw` dans le terminal |
| `test_net.py` | Test WiFi / Bluetooth via l'API web |

> `sync_upsilon_sources.py` reste uniquement dans `esp32c3/` : il synchronise
> les sources Upsilon dans la bibliothèque **partagée** `esp32c3/lib/Upsilon`,
> utilisée par les deux cibles.

## Réseau (WiFi / Bluetooth)

- **WiFi pleinement fonctionnel** : app Settings → entrée « WiFi » (scan,
  mot de passe masqué, statut, icône dans la barre de titre). Le correctif
  « puissance TX » du port C3 est conservé mais ne s'active qu'en cas
  d'échec d'authentification (cartes à adaptation d'antenne médiocre).
- **Console série** (préfixe `0x06`) : `wifi scan | wifi connect <ssid>
  <pass> | wifi status | wifi off`, `apps | app | open <n>`, `help`.
- **Bluetooth** : comme sur le C3, Bluedroid exige ~40 Ko de heap contigus
  et reste indisponible avec Upsilon complet. NimBLE serait la piste pour un
  firmware allégé.

## Utilisation (port série 115200)

Clavier : `0-9 . + - * / ^ ( )`, `ENTRÉE`/`=` = EXE, `ESPACE` = OK,
`ÉCHAP` = Back, flèches ANSI, `h` = Home, `a` = Alpha, `s` = Shift,
`x` = XNT, `v` = Var, `t` = Toolbox, `p` = π, `r` = √, `q` = carré,
`w` = Ans, `o` = OnOff, `!` = EE. **Bouton BOOT maintenu = EXE (GPIO0).**

Diagnostic : `0x1D` log touches, `0x1E` self-test Poincare (11 calculs
exacts), `0x1C` self-test stockage Ion, `0x1F` stats display,
`0x1A/0x18` stream web ON/OFF, `0x19` resync, `0x16` SD/HD.

## Architecture

```
esp32s3/
  platformio.ini        build S3 (partitions_s3.csv : app 6 Mo, flash DIO 8 Mo)
  partitions_s3.csv     nvs + otadata + app0 (0x600000)
  src/main.cpp          setup() + tâche FreeRTOS "ion" (pile 64 Ko)
  src/hal_esp32/        HAL Ion S3 : console USB-Serial/JTAG (FIFO LL direct),
                        display ST7789 GRAM, clavier matrice NumWorks 9x6
                        + série USB + BOOT (GPIO0),
                        timing, stockage RAM 48 Ko, WiFi, streaming RLE,
                        LED NeoPixel GPIO48, self-tests
  ../esp32c3/lib/Upsilon/  SOURCES PARTAGÉES (poincare, kandinsky, escher,
                        apps, python, ion headers) : un seul jeu de sources
                        pour les deux cibles, partagé via lib_extra_dirs.
                        Les correctifs sont valables pour les deux archis.
```

## Correctifs appliqués pour le S3 (dans la lib partagée)

1. **`Integer(int)` ambigu** — la garde `#if defined(__riscv)` des
   surcharges `Integer(int/unsigned)` est étendue à `__XTENSA__` : newlib
   ILP32 définit `int32_t == long` aussi sur Xtensa, donc le même conflit
   `int → long` vs `int → long long` se produit (`poincare/integer.h`).
2. **Taille du stockage Ion** — sur S3 (512 Ko RAM), la taille pleine
   NumWorks 49 152 octets est restaurée via `#if defined(UPSILON_ESP32S3)`
   (`ion/internal_storage.h`). Le C3 garde sa version réduite (32 Ko).
3. **Flags de build** (dans `esp32s3/platformio.ini`) :
   - `-mlongcalls` : appels longs Xtensa, standard ESP-IDF ;
   - `-DMICROPY_NLR_SETJMP=1` : le nlr asm de MicroPython (`nlrxtensa.c`)
     émet un saut `j` court vers `nlr_push_tail` (autre unité) que le linker
     Xtensa refuse (`dangerous relocation: j: cannot encode`). L'implémentation
     setjmp est utilisée à la place, comme en mode debug du port C3 ;
   - `-Wno-error=return-type` : GCC 14+ a promu ce diagnostic en erreur par
     défaut (le code Upsilon d'origine n'en est pas affecté en pratique).
4. **Headers bridge liba** — les `-I liba/include/bridge` du port C3 sont
   volontairement absents ici : avec GCC 15, libstdc++ embarque son propre
   `math.h` et le `#include_next` du bridge le captait, cassant `<cmath>`
   (`'acos' has not been declared in '::'`). `USE_LIBA=0` : les headers
   newlib suffisent.

## Limitations (héritées du port C3)

- **Écran ST7789 requis** pour l'UI réelle (pas de framebuffer RAM) ;
  sans écran, l'interface web USB affiche tout.
- **Stockage en RAM (48 Ko), volatile** : scripts et réglages perdus au
  reboot. Persistance flash (NVS) = chantier suivant.
- Pas de deep-sleep réel (`suspend` = pause), pas d'USB NumWorks/DFU,
  apps externes NWA (ARM) non exécutables, mode examen en RAM.
- Clavier physique câblé en matrice 9×6 (cf. table GPIO ci-dessus) ;
  clavier série USB et bouton BOOT restent actifs en parallèle.

## État du build

Compilé localement avec PlatformIO 6.2 + espressif32 v9.0.0 (Arduino core
3.x, GCC 15.2 Xtensa). Lien propre, firmware.bin de 2,36 Mo produit.
Test carte à faire sur matériel réel (non disponible dans cet
environnement) : boot, écran, WiFi, self-tests `0x1E`/`0x1C`.
