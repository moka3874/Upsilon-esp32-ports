# Upsilon 1.1.2 — portage ESP32-C3

Firmware Upsilon 1.1.2 complet (moteur exact Poincaré, MicroPython + ulab, 12 apps) sur ESP32-C3, rendu sur écran ST7789 320×240, avec interface écran & clavier dans le navigateur via le port série USB.

> 🇬🇧 You don't understand French? [Read the English README](./README.md)! 🇬🇧

**Fonctionne** : écran ST7789 320×240 · WiFi (scan/connexion) · interface web · calcul exact Poincaré · stockage Ion · LED RGB · self-tests.
**Pas encore** : Bluetooth (BLE) · stockage persistant (RAM seulement) · clavier matriciel GPIO (touches via USB série ou bouton BOOT) · apps externes NWA.

## Matériel

- ESP32-C3 (DevKitM-1 / SuperMini, flash 4 Mo, USB natif)
- Écran TFT ST7789 320×240 en SPI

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

GPIO8 : LED NeoPixel. GPIO9 : bouton BOOT = touche EXE.

## Compiler et flasher

```powershell
python -m pip install platformio
python -m platformio run -d esp32c3 -t upload
```

Le port est réglé sur `COM5` dans `platformio.ini` — remplacez-le par le vôtre (Windows : Gestionnaire de périphériques).

## Interface web

```powershell
python esp32c3/web_screen.py --port COM5 --web 8000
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
- Pas de FPU : flottants plus lents (calcul exact Poincaré non affecté).
- Apps externes NWA inexécutables (binaires ARM).

Doc complète (performances, correctifs du port, protocole stream, architecture) : [esp32c3/README_ESP32C3.md](esp32c3/README_ESP32C3.md).

## Licence

Upsilon est sous [licence CC BY-NC-SA 4.0](https://creativecommons.org/licenses/by-nc-sa/4.0/legalcode) (héritée d'Epsilon/Omega). NumWorks est une marque de NumWorks SAS, sans lien avec ce projet.
