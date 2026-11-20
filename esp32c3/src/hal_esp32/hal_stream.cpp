// HAL ESP32-C3 : streaming d'ecran vers le PC.
#include "hal_stream.h"
#include "hal_console.h"
#include <apps/apps_container.h>
#include <Arduino.h>
#include <string.h>

#define STX 0x02
#define ETX 0x03
#define ESCB 0x1B

static bool sStreamOn = false;
// Basse résolution 160x120 sur demande (bouton SD/HD, 0x16) : 4x moins de
// données pour debugger vite. HD 320x240 par défaut (texte lisible).
static bool sLowRes = false;
static uint32_t sPacketsSent = 0;
static uint32_t sPacketsDropped = 0;

void halStreamSetLowRes(bool low) {
  if (low == sLowRes) {
    if (sStreamOn) halStreamRefresh();
    return;
  }
  sLowRes = low;
  if (sStreamOn) {
    const char * info = sLowRes ? "UPSILON_STREAM 160x120 RGB565"
                                : "UPSILON_STREAM 320x240 RGB565";
    extern void halStreamPacket(char type, const void * payload, uint16_t len);
    halStreamPacket('I', info, strlen(info));
    halStreamRefresh();
  }
}

bool halStreamLowRes() { return sLowRes; }

void halStreamSet(bool on) {
  bool was = sStreamOn;
  sStreamOn = on;
  if (on) {
    // Toujours re-annoncer les dimensions (meme si deja actif) + resync.
    const char * info = sLowRes ? "UPSILON_STREAM 160x120 RGB565"
                                : "UPSILON_STREAM 320x240 RGB565";
    extern void halStreamPacket(char type, const void * payload, uint16_t len);
    halStreamPacket('I', info, strlen(info));
    halStreamRefresh();
  } else if (was) {
    // rien a signaler
  }
}

bool halStreamOn() { return sStreamOn; }

void halStreamRefresh() {
  AppsContainer * c = AppsContainer::sharedAppsContainer();
  if (c) c->redrawWindow(true);
}

// Tampon de staging : paquet pre-encode (echappement) puis envoi atomique.
// Max : 4 (hdr) + 8 (rect) + 2*1400 (pixels echappes x2) + 1 (chk) + 1 (ETX).
static uint8_t sStage[6000];

// Envoi FIFO direct (bloquant jusqu'a emission), via la console.
static bool streamSendAll(const uint8_t * data, size_t len) {
  Con.writeRaw(data, len);
  return true;
}

// Construit une trame complete dans sStage : STX TYPE LEN16 PAYLOAD(chk) ETX.
// CHK = XOR(TYPE, LEN0, LEN1, payload...). Retourne la taille totale.
static size_t buildPacket(char type, const uint8_t * payload, uint16_t len) {
  size_t o = 0;
  uint8_t chk = 0;
  sStage[o++] = STX;
  sStage[o++] = (uint8_t)type;
  sStage[o++] = (uint8_t)(len & 0xFF);
  sStage[o++] = (uint8_t)(len >> 8);
  chk ^= (uint8_t)type ^ (uint8_t)(len & 0xFF) ^ (uint8_t)(len >> 8);
  for (uint16_t i = 0; i < len; i++) {
    uint8_t b = payload[i];
    chk ^= b;
    if (b == STX || b == ETX || b == ESCB) {
      sStage[o++] = ESCB;
      sStage[o++] = (uint8_t)(b ^ 0x20);
    } else {
      sStage[o++] = b;
    }
  }
  uint8_t cb = chk;
  if (cb == STX || cb == ETX || cb == ESCB) {
    sStage[o++] = ESCB;
    sStage[o++] = (uint8_t)(cb ^ 0x20);
  } else {
    sStage[o++] = cb;
  }
  sStage[o++] = ETX;
  return o;
}

void halStreamPacket(char type, const void * payload, uint16_t len) {
  if (!sStreamOn) return;
  size_t total = buildPacket(type, (const uint8_t *)payload, len);
  if (streamSendAll(sStage, total)) sPacketsSent++;
  else sPacketsDropped++;
}

uint32_t halStreamDropped() { return sPacketsDropped; }

// Envoi d'un rect : x,y,w,h (8 o) + pixels RGB565 (MSB first), en morceaux.
// Decoupe en bandes de lignes pleine largeur (<= 700 px / paquet).
// En basse résolution : sous-échantillonnage 2:1 (1 px sur 2x2).
void halStreamRect(int x, int y, int w, int h, const KDColor * pixels) {
  if (!sStreamOn || w <= 0 || h <= 0) return;
  int sx = x, sy = y, sw = w, sh = h;
  if (sLowRes) {
    sx = x / 2; sy = y / 2; sw = w / 2; sh = h / 2;
    if (sw <= 0 || sh <= 0) return;
  }
  int rowsPerPacket = 700 / sw;
  if (rowsPerPacket < 1) rowsPerPacket = 1;
  if (rowsPerPacket > sh) rowsPerPacket = sh;
  for (int r = 0; r < sh; r += rowsPerPacket) {
    int rows = sh - r;
    if (rows > rowsPerPacket) rows = rowsPerPacket;
    uint8_t rh[8] = {
      (uint8_t)(sx & 0xFF), (uint8_t)(sx >> 8),
      (uint8_t)((sy + r) & 0xFF), (uint8_t)((sy + r) >> 8),
      (uint8_t)(sw & 0xFF), (uint8_t)(sw >> 8),
      (uint8_t)(rows & 0xFF), (uint8_t)(rows >> 8)};
    // Staging : entete rect (8 o) + pixels bruts MSB-first dans tmp.
    uint8_t tmp[8 + 2 * 700];
    for (int i = 0; i < 8; i++) tmp[i] = rh[i];
    const KDColor * row = pixels + r * w;
    if (sLowRes) {
      for (int j = 0; j < rows; j++) {
        const KDColor * src = pixels + ((r + j) * 2) * w;
        for (int i = 0; i < sw; i++) {
          uint16_t px = (uint16_t)src[i * 2];
          tmp[8 + 2 * (j * sw + i)] = (px >> 8) & 0xFF;
          tmp[8 + 2 * (j * sw + i) + 1] = px & 0xFF;
        }
      }
    } else {
      for (int i = 0; i < w * rows; i++) {
        uint16_t px = (uint16_t)row[i];
        tmp[8 + 2 * i] = (px >> 8) & 0xFF;
        tmp[8 + 2 * i + 1] = px & 0xFF;
      }
    }
    (void)row;
    int npx = sw * rows;
    size_t o = 0;
    uint8_t chk = 0;
    // RLE : [count u16 LE][hi][lo]. Rentable sur UI (aplats + texte 2 couleurs).
    // Pire cas : 4 o/px -> on retombe sur brut 'P' si plus gros.
    uint8_t rle[4 * 700];
    int nruns = 0;
    {
      int i = 0;
      while (i < npx && nruns < 700) {
        uint8_t hi = tmp[8 + 2 * i], lo = tmp[8 + 2 * i + 1];
        int c = 1;
        while (i + c < npx && c < 65535 &&
               tmp[8 + 2 * (i + c)] == hi && tmp[8 + 2 * (i + c) + 1] == lo) {
          c++;
        }
        rle[4 * nruns] = (uint8_t)(c & 0xFF);
        rle[4 * nruns + 1] = (uint8_t)(c >> 8);
        rle[4 * nruns + 2] = hi;
        rle[4 * nruns + 3] = lo;
        nruns++;
        i += c;
      }
    }
    bool useRle = (4 * nruns < 2 * npx);
    char ptype = useRle ? 'R' : 'P';
    uint16_t plen = (uint16_t)(8 + (useRle ? 4 * nruns : 2 * npx));
    // Re-emet l'entete avec le bon type/longueur (chk recalcule).
    o = 0;
    chk = 0;
    sStage[o++] = STX;
    sStage[o++] = (uint8_t)ptype;
    sStage[o++] = (uint8_t)(plen & 0xFF);
    sStage[o++] = (uint8_t)(plen >> 8);
    chk ^= (uint8_t)ptype ^ (uint8_t)(plen & 0xFF) ^ (uint8_t)(plen >> 8);
    if (useRle) {
      for (int i = 0; i < 8; i++) {
        uint8_t b = rh[i];
        chk ^= b;
        if (b == STX || b == ETX || b == ESCB) {
          sStage[o++] = ESCB;
          sStage[o++] = (uint8_t)(b ^ 0x20);
        } else {
          sStage[o++] = b;
        }
      }
      for (int i = 0; i < 4 * nruns; i++) {
        uint8_t b = rle[i];
        chk ^= b;
        if (b == STX || b == ETX || b == ESCB) {
          sStage[o++] = ESCB;
          sStage[o++] = (uint8_t)(b ^ 0x20);
        } else {
          sStage[o++] = b;
        }
      }
    } else {
      for (int i = 0; i < 8 + 2 * npx; i++) {
        uint8_t b = tmp[i];
        chk ^= b;
        if (b == STX || b == ETX || b == ESCB) {
          sStage[o++] = ESCB;
          sStage[o++] = (uint8_t)(b ^ 0x20);
        } else {
          sStage[o++] = b;
        }
      }
    }
    if (chk == STX || chk == ETX || chk == ESCB) {
      sStage[o++] = ESCB;
      sStage[o++] = (uint8_t)(chk ^ 0x20);
    } else {
      sStage[o++] = chk;
    }
    sStage[o++] = ETX;
    if (streamSendAll(sStage, o)) sPacketsSent++;
    else sPacketsDropped++;
  }
}

void halStreamUniform(int x, int y, int w, int h, KDColor c) {
  if (!sStreamOn) return;
  if (sLowRes) {
    x /= 2; y /= 2; w /= 2; h /= 2;
    if (w <= 0 || h <= 0) return;
  }
  uint16_t px = (uint16_t)c;
  uint8_t p[10] = {
    (uint8_t)(x & 0xFF), (uint8_t)(x >> 8),
    (uint8_t)(y & 0xFF), (uint8_t)(y >> 8),
    (uint8_t)(w & 0xFF), (uint8_t)(w >> 8),
    (uint8_t)(h & 0xFF), (uint8_t)(h >> 8),
    (uint8_t)((px >> 8) & 0xFF), (uint8_t)(px & 0xFF)};
  halStreamPacket('U', p, 10);
}
