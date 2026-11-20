// HAL ESP32-C3 : app TikTok. Le PC (tiktok.py) telecharge/decode les videos
// TikTok et envoie les images par USB ; ici on les affiche directement dans la
// GRAM du ST7789 et on remonte les commandes au PC.
//
// Deux formats de trame (le header est identique) :
//   0x13 : RGB565 big-endian (2 octets/pixel) - qualite max, ~3 img/s
//   0x14 : RGB332 (1 octet/pixel)             - ~6 img/s, 256 couleurs
#include "hal_console.h"
#include "hal_display.h"
#include <ion/tiktok.h>
#include <stdint.h>

static volatile bool sActive = false;

namespace Ion {
namespace TikTok {

void setActive(bool on) {
  if (on == sActive) {
    return;
  }
  sActive = on;
  Con.println(on ? "[tk] start" : "[tk] stop");
}

bool active() { return sActive; }

void requestNext() { Con.println("[tk] next"); }
void requestPrevious() { Con.println("[tk] prev"); }
void toggleLike() { Con.println("[tk] like"); }
void requestDislike() { Con.println("[tk] dislike"); }

}
}

#define TK_FRAME_ACK 0x11

// Table RGB332 -> RGB565 (paquet RRRGGGBB).
static uint16_t sLut332[256];
static bool sLutReady = false;
static void buildLut332() {
  for (int i = 0; i < 256; i++) {
    int r3 = (i >> 5) & 7, g3 = (i >> 2) & 7, b2 = i & 3;
    int R = r3 * 255 / 7, G = g3 * 255 / 7, B = b2 * 255 / 3;
    sLut332[i] = (uint16_t)(((R >> 3) << 11) | ((G >> 2) << 5) | (B >> 3));
  }
  sLutReady = true;
}

// Reception d'une image : [x u16][y u16][w u16][h u16] (LE) + donnees.
void halTikTokReceiveFrame(bool rgb332) {
  uint8_t hdr[8];
  if (!Con.readInto(hdr, 8, 2000)) {
    return;
  }
  int x = hdr[0] | (hdr[1] << 8);
  int y = hdr[2] | (hdr[3] << 8);
  int w = hdr[4] | (hdr[5] << 8);
  int h = hdr[6] | (hdr[7] << 8);
  if (w <= 0 || h <= 0 || x < 0 || y < 0 || x + w > 320 || y + h > 240) {
    Con.println("[tk] trame invalide");
    return;
  }
  size_t npix = (size_t)w * (size_t)h;
  halDisplayVideoBegin(x, y, w, h);

  if (!rgb332) {
    size_t total = npix * 2u;
    static uint8_t buf[2048];
    size_t got = 0;
    while (got < total) {
      size_t chunk = total - got;
      if (chunk > sizeof(buf)) chunk = sizeof(buf);
      if (!Con.readInto(buf, chunk, 4000)) break;
      halDisplayVideoData(buf, (unsigned)chunk);
      got += chunk;
    }
  } else {
    if (!sLutReady) buildLut332();
    static uint8_t in[1024];
    static uint8_t out[2048];  // 1024 pixels -> 2048 octets RGB565
    size_t got = 0;
    while (got < npix) {
      size_t chunk = npix - got;
      if (chunk > sizeof(in)) chunk = sizeof(in);
      if (!Con.readInto(in, chunk, 4000)) break;
      for (size_t i = 0; i < chunk; i++) {
        uint16_t v = sLut332[in[i]];
        out[2 * i] = (uint8_t)(v >> 8);
        out[2 * i + 1] = (uint8_t)v;
      }
      halDisplayVideoData(out, (unsigned)(chunk * 2));
      got += chunk;
    }
  }
  halDisplayVideoEnd();
  uint8_t ack = TK_FRAME_ACK;
  Con.writeRaw(&ack, 1);
}
