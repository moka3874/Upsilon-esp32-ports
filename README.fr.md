# Upsilon 1.1.2 — portages ESP32-C3 et ESP32-S3

Firmware Upsilon 1.1.2 complet (moteur exact Poincaré, MicroPython + ulab, 12 apps) tournant sur ESP32-C3 **et** ESP32-S3, rendu sur écran ST7789 320×240, avec interface écran & clavier dans le navigateur via le port série USB.

> 🇬🇧 You don't understand French? [Read the English README](./README.md)! 🇬🇧

**Fonctionne** : écran ST7789 320×240 · WiFi (scan/connexion) · interface web · calcul exact Poincaré · stockage Ion · LED RGB · self-tests.
**Spécifique au S3** : clavier matriciel NumWorks 9×6 physique · FPU simple précision (flottants rapides) · stockage Ion 48 Ko.
**Pas encore** : Bluetooth (BLE) · stockage persistant (RAM seulement) · clavier matriciel GPIO sur C3 (touches via USB série ou bouton BOOT) · apps externes NWA.

## Matériel

Les deux cibles partagent le même code firmware (`esp32c3/lib/Upsilon`) et la même interface série/web ; seuls le HAL de la carte, le câblage et la configuration de build diffèrent.

| | ESP32-C3 (`esp32c3/`) | ESP32-S3 (`esp32s3/`) |
|---|---|---|
| CPU | RISC-V 160 MHz, soft-float | Xtensa LX7 240 MHz, FPU (simple précision) |
| RAM / flash | 320 Ko / 4 Mo | 512 Ko / 8 Mo |
| Stockage Ion | 32 Ko (réduit, RAM) | 48 Ko (taille pleine NumWorks) |
| Clavier | série USB + bouton BOOT | matrice NumWorks 9×6 + série USB + bouton BOOT |
| BOOT = EXE | GPIO9 | GPIO0 |
| LED NeoPixel | GPIO8 | GPIO48 |
| Carte | DevKitM-1 / SuperMini | ESP32-S3-DevKitC-1 (N8R2/N16R8 OK) |

### Câblage écran (ST7789 320×240, SPI)

| ST7789 | ESP32-C3 (GPIO) | ESP32-S3 (GPIO) |
|--------|-----------------|-----------------|
| MOSI (SDA) | 6 | 11 |
| SCLK (SCL) | 7 | 12 |
| CS | 10 | 10 |
| DC | 20 | 9 |
| RST | 21 | 8 |
| BL (rétroéclairage) | 5 | 21 |
| VCC | 3V3 | 3V3 |
| GND | GND | GND |

Sur le S3, GPIO19/20 sont réservés à l'USB natif, d'où le câblage différent (bus FSPI matériel, broches de strapping évitées). Utilisez toujours le connecteur **« USB »** de la carte (USB-Serial/JTAG natif), pas « COM/UART » qui passe par le pont CH343. Le câblage de la matrice clavier NumWorks sur S3 est optionnel et détaillé dans le README du port S3.

## Compiler et flasher

```powershell
python -m pip install platformio

# ESP32-C3
python -m platformio run -d esp32c3 -t upload

# ESP32-S3
python -m platformio run -d esp32s3 -t upload
```

Le port C3 est réglé sur `COM5` dans son `platformio.ini` — remplacez-le par le vôtre (Windows : Gestionnaire de périphériques). Le port S3 laisse PlatformIO détecter automatiquement le port USB.

## Interface web

```powershell
# ESP32-C3
python esp32c3/web_screen.py --port COM5 --web 8000

# ESP32-S3 (même client, protocole série identique)
python esp32s3/web_screen.py --port COM5 --web 8000
# -> http://localhost:8000
```

**Connect screen** streame l'écran dans le navigateur (canvas + SSE) et renvoie les touches (clavier physique + boutons). La console est colorée par niveau : error, warning, info, debug.

## Clavier série (115200 bauds)

`0-9 . + - * / ^ ( )` · `Entrée`/`=` = EXE · `Espace` = OK · `Échap` = Back · flèches · `h` Home · `a` Alpha · `s` Shift · `x` XNT · `v` Var · `t` Toolbox · `p` π · `r` √ · `q` carré · `w` Ans · `o` OnOff · `!` EE.

Diagnostic : `0x1D` log verbeux touches · `0x1E` self-test Poincaré · `0x1C` self-test stockage · `0x1F` stats display.

## WiFi

Sur la calculatrice : **Settings → WiFi** (première entrée) — scanner, choisir le réseau, taper le mot de passe, EXE. Une icône WiFi s'affiche dans la barre de titre une fois connecté.
Console série (préfixe `0x06`) : `wifi scan | wifi connect <ssid> <pass> | wifi status | wifi off`.

## Limitations

- Stockage en RAM : scripts et réglages perdus au reboot.
- Écran requis pour voir l'UI (sinon interface web).
- Le C3 n'a pas de FPU : flottants plus lents (calcul exact Poincaré non affecté). Le S3 dispose d'une FPU simple précision.
- Apps externes NWA inexécutables (binaires ARM).

Doc complète : [esp32c3/README_ESP32C3.md](esp32c3/README_ESP32C3.md) et [esp32s3/README_ESP32S3.md](esp32s3/README_ESP32S3.md).

## Licence

Upsilon est sous [licence CC BY-NC-SA 4.0](https://creativecommons.org/licenses/by-nc-sa/4.0/legalcode) (héritée d'Epsilon/Omega). NumWorks est une marque de NumWorks SAS, sans lien avec ce projet.
