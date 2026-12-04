# Upsilon 1.1.2 — ESP32-C3 port

Full Upsilon 1.1.2 firmware (exact Poincaré engine, MicroPython + ulab, 12 apps) running on an ESP32-C3, rendered on a ST7789 320×240 display, with a browser-based screen & keyboard UI over USB serial.

> 🇫🇷 Vous ne comprenez pas l'anglais ? Vous êtes francophone ? Regardez le [*LISEZ-MOI* français](./README.fr.md) ! 🇫🇷

**Works**: ST7789 320×240 display · WiFi (scan/connect) · web UI · exact Poincaré math · Ion storage · RGB LED · self-tests.
**Not yet**: Bluetooth (BLE) · persistent storage (RAM only) · GPIO key matrix (keys via USB serial or BOOT button) · external NWA apps.

## Hardware

- ESP32-C3 (DevKitM-1 / SuperMini, 4 MB flash, native USB)
- ST7789 320×240 SPI TFT display

| ST7789 | ESP32-C3 (GPIO) |
|--------|-----------------|
| MOSI (SDA) | 6 |
| SCLK (SCL) | 7 |
| CS | 10 |
| DC | 20 |
| RST | 21 |
| BL (backlight) | 5 |
| VCC | 3V3 |
| GND | GND |

GPIO8: onboard NeoPixel LED. GPIO9: BOOT button = EXE key.

## Build & flash

```powershell
python -m pip install platformio
python -m platformio run -d esp32c3 -t upload
```

The port is set to `COM5` in `platformio.ini` — change it to yours (Windows: Device Manager).

## Web UI

```powershell
python esp32c3/web_screen.py --port COM5 --web 8000
# -> http://localhost:8000
```

**Connect screen** streams the display into the browser (canvas + SSE) and sends keys back (physical keyboard + on-screen buttons). Console output is colored by level: error, warning, info, debug.

## Serial keyboard (115200 baud)

`0-9 . + - * / ^ ( )` · `Enter`/`=` = EXE · `Space` = OK · `Esc` = Back · arrow keys · `h` Home · `a` Alpha · `s` Shift · `x` XNT · `v` Var · `t` Toolbox · `p` π · `r` √ · `q` square · `w` Ans · `o` OnOff · `!` EE.

Diagnostics: `0x1D` verbose key log · `0x1E` Poincaré self-test · `0x1C` storage self-test · `0x1F` display stats.

## WiFi

On the calculator: **Settings → WiFi** (first entry) — scan, pick a network, type the password, EXE. A WiFi icon shows in the title bar while connected.
Serial console (`0x06` prefix): `wifi scan | wifi connect <ssid> <pass> | wifi status | wifi off`.

## Limitations

- Storage lives in RAM: scripts and settings are lost on reboot.
- A display is required to see the UI (otherwise use the web UI).
- No FPU: floats are slower (exact Poincaré math unaffected).
- External NWA apps can't run (ARM binaries).

Full details (performance, port patches, stream protocol, architecture): [esp32c3/README_ESP32C3.md](esp32c3/README_ESP32C3.md) (French).

## License

Upsilon is released under the [CC BY-NC-SA 4.0 license](https://creativecommons.org/licenses/by-nc-sa/4.0/legalcode) (inherited from Epsilon/Omega). NumWorks is a trademark of NumWorks SAS and is not affiliated with this project.
