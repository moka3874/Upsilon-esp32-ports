# Upsilon 1.1.2 — ESP32-C3 & ESP32-S3 ports

Full Upsilon 1.1.2 firmware (exact Poincaré engine, MicroPython + ulab, 12 apps) running on ESP32-C3 **and** ESP32-S3, rendered on a ST7789 320×240 display, with a browser-based screen & keyboard UI over USB serial.

> 🇫🇷 Vous ne comprenez pas l'anglais ? Vous êtes francophone ? Regardez le [*LISEZ-MOI* français](./README.fr.md) ! 🇫🇷

**Works**: ST7789 320×240 display · WiFi (scan/connect) · web UI · exact Poincaré math · Ion storage · RGB LED · self-tests.
**Works on S3 only**: physical NumWorks 9×6 key matrix · single-precision FPU (fast floats) · 48 KB Ion storage.
**Not yet**: Bluetooth (BLE) · persistent storage (RAM only) · GPIO key matrix on C3 (keys via USB serial or BOOT button) · external NWA apps.

## Hardware

Both targets share the same firmware sources (`esp32c3/lib/Upsilon`) and the same serial/web UI; only the board HAL, pinout and build config differ.

| | ESP32-C3 (`esp32c3/`) | ESP32-S3 (`esp32s3/`) |
|---|---|---|
| CPU | RISC-V 160 MHz, soft-float | Xtensa LX7 240 MHz, FPU (single precision) |
| RAM / flash | 320 KB / 4 MB | 512 KB / 8 MB |
| Ion storage | 32 KB (reduced, RAM) | 48 KB (full NumWorks size) |
| Keyboard | USB serial + BOOT button | NumWorks 9×6 matrix + USB serial + BOOT button |
| BOOT = EXE | GPIO9 | GPIO0 |
| NeoPixel LED | GPIO8 | GPIO48 |
| Board | DevKitM-1 / SuperMini | ESP32-S3-DevKitC-1 (N8R2/N16R8 OK) |

### Display wiring (ST7789 320×240, SPI)

| ST7789 | ESP32-C3 (GPIO) | ESP32-S3 (GPIO) |
|--------|-----------------|-----------------|
| MOSI (SDA) | 6 | 11 |
| SCLK (SCL) | 7 | 12 |
| CS | 10 | 10 |
| DC | 20 | 9 |
| RST | 21 | 8 |
| BL (backlight) | 5 | 21 |
| VCC | 3V3 | 3V3 |
| GND | GND | GND |

On the S3, GPIO19/20 are reserved for native USB, hence the different pinout (hardware FSPI bus, strapping pins avoided). Always use the board's **"USB"** connector (native USB-Serial/JTAG), not the "COM/UART" one that goes through the CH343 bridge. Wiring the NumWorks keyboard matrix on the S3 is optional and documented in the S3 port README.

## Build & flash

```powershell
python -m pip install platformio

# ESP32-C3
python -m platformio run -d esp32c3 -t upload

# ESP32-S3
python -m platformio run -d esp32s3 -t upload
```

The C3 port is set to `COM5` in its `platformio.ini` — change it to yours (Windows: Device Manager). The S3 port lets PlatformIO auto-detect the USB port.

## Web UI

```powershell
# ESP32-C3
python esp32c3/web_screen.py --port COM5 --web 8000

# ESP32-S3 (same client, identical serial protocol)
python esp32s3/web_screen.py --port COM5 --web 8000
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
- C3 has no FPU: floats are slower there (exact Poincaré math unaffected). The S3 has a single-precision FPU.
- External NWA apps can't run (ARM binaries).

Full details: [esp32c3/README_ESP32C3.md](esp32c3/README_ESP32C3.md) and [esp32s3/README_ESP32S3.md](esp32s3/README_ESP32S3.md) (French).

## License

Upsilon is released under the [CC BY-NC-SA 4.0 license](https://creativecommons.org/licenses/by-nc-sa/4.0/legalcode) (inherited from Epsilon/Omega). NumWorks is a trademark of NumWorks SAS and is not affiliated with this project.
