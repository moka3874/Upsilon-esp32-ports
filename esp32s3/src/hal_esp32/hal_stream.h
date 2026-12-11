// HAL ESP32-S3 : streaming d'ecran vers le PC (interface web USB).
// Protocole (ESP32 -> PC), octets :
//   STX(0x02) TYPE(1) LEN(2, LE) PAYLOAD ETX(0x03)
//   echappement dans PAYLOAD : STX/ETX/ESC(0x1B) -> ESC, octet^0x20.
// Types : 'I' = info "UPSILON_STREAM 320x240", 'P' = pushRect,
//         'U' = pushUniform. Rect : x,y,w,h uint16 LE + pixels RGB565.
// Le texte console existant continue de transiter en clair.
#pragma once
#include <stdint.h>
#include <kandinsky/color.h>

// Active/coupe le streaming. A l'activation : INFO + redraw complet.
void halStreamSet(bool on);
bool halStreamOn();
// Demande un nouveau rendu complet (resync web).
void halStreamRefresh();
// Basse résolution 160x120 (défaut, rapide) <-> 320x240. + resync.
void halStreamSetLowRes(bool low);
bool halStreamLowRes();
// Emis par Ion::Display (display -> stream + SPI).
void halStreamRect(int x, int y, int w, int h, const KDColor * pixels);
void halStreamUniform(int x, int y, int w, int h, KDColor c);
