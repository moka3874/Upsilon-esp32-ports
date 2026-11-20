// HAL ESP32-C3 : Ion::Display sur ST7789 (GRAM).
#include "hal_display.h"
#include "hal_console.h"
#include "hal_stream.h"
#include <ion/display.h>
#include <Arduino.h>
#include <SPI.h>

#define TFT_MOSI 6
#define TFT_SCLK 7
#define TFT_CS   10
#define TFT_DC   20
#define TFT_RST  21
#define TFT_BL   5

static uint32_t sPushCount = 0;
static uint32_t sPushPixels = 0;

static void tftCmd(uint8_t c) {
  digitalWrite(TFT_DC, kGpioLow); digitalWrite(TFT_CS, kGpioLow);
  SPI.transfer(c);
  digitalWrite(TFT_CS, kGpioHigh);
}

static void tftData(uint8_t d) {
  digitalWrite(TFT_DC, kGpioHigh); digitalWrite(TFT_CS, kGpioLow);
  SPI.transfer(d);
  digitalWrite(TFT_CS, kGpioHigh);
}

static void tftWindow(int x, int y, int w, int h) {
  int x1 = x + w - 1, y1 = y + h - 1;
  tftCmd(0x2A);
  tftData((x >> 8) & 0xFF); tftData(x & 0xFF);
  tftData((x1 >> 8) & 0xFF); tftData(x1 & 0xFF);
  tftCmd(0x2B);
  tftData((y >> 8) & 0xFF); tftData(y & 0xFF);
  tftData((y1 >> 8) & 0xFF); tftData(y1 & 0xFF);
  tftCmd(0x2C);
  digitalWrite(TFT_DC, kGpioHigh); digitalWrite(TFT_CS, kGpioLow);
}

static void tftEnd() {
  digitalWrite(TFT_CS, kGpioHigh);
}

// --- Streaming video direct (TikTok) ---
static bool sVideoOpen = false;

void halDisplayVideoBegin(int x, int y, int w, int h) {
  SPI.beginTransaction(SPISettings(40000000, MSBFIRST, SPI_MODE0));
  tftWindow(x, y, w, h);  // laisse DC haut, CS bas : on peut ecrire les pixels
  sVideoOpen = true;
}

void halDisplayVideoData(const uint8_t * data, unsigned len) {
  if (!sVideoOpen) return;
  SPI.writeBytes(data, (size_t)len);
}

void halDisplayVideoEnd() {
  if (!sVideoOpen) return;
  tftEnd();
  SPI.endTransaction();
  sVideoOpen = false;
  sPushCount++;
}

void halDisplayInit() {
  pinMode(TFT_CS, kGpioOutput);
  pinMode(TFT_DC, kGpioOutput);
  pinMode(TFT_RST, kGpioOutput);
  pinMode(TFT_BL, kGpioOutput);
  digitalWrite(TFT_BL, kGpioHigh);
  digitalWrite(TFT_CS, kGpioHigh);
  digitalWrite(TFT_RST, kGpioHigh); delay(20);
  digitalWrite(TFT_RST, kGpioLow); delay(20);
  digitalWrite(TFT_RST, kGpioHigh); delay(120);
  SPI.begin(TFT_SCLK, -1, TFT_MOSI, TFT_CS);
  SPI.beginTransaction(SPISettings(40000000, MSBFIRST, SPI_MODE0));
  tftCmd(0x01); delay(150);   // SWRESET
  tftCmd(0x11); delay(150);   // SLPOUT
  tftCmd(0x3A); tftData(0x55);// 16-bit / pixel
  tftCmd(0x36); tftData(0x70);// MADCTL : paysage 320x240 (MX|MV|RGB)
  tftCmd(0x21);               // INVON
  tftCmd(0x13); delay(10);    // NORON
  tftCmd(0x29); delay(50);    // DISPON
  SPI.endTransaction();
}

void halDisplayStats() {
  Con.printf("Display : %u push, %u pixels, GRAM ST7789 320x240\r\n",
             sPushCount, sPushPixels);
}

namespace Ion {
namespace Display {

// Tampon d'envoi : 512 pixels (1 Ko), octets echanges (MSB first).
static uint8_t sChunk[1024];

void pushRect(KDRect r, const KDColor * pixels) {
  if (r.isEmpty()) return;
  int n = r.width() * r.height();
  SPI.beginTransaction(SPISettings(40000000, MSBFIRST, SPI_MODE0));
  tftWindow(r.x(), r.y(), r.width(), r.height());
  int i = 0;
  while (i < n) {
    int c = n - i;
    if (c > 512) c = 512;
    for (int j = 0; j < c; j++) {
      uint16_t px = (uint16_t)pixels[i + j];
      sChunk[2 * j] = (px >> 8) & 0xFF;
      sChunk[2 * j + 1] = px & 0xFF;
    }
    SPI.writeBytes(sChunk, (size_t)(2 * c));
    i += c;
  }
  tftEnd();
  SPI.endTransaction();
  sPushCount++; sPushPixels += (uint32_t)n;
  halStreamRect(r.x(), r.y(), r.width(), r.height(), pixels);
}

void pushRectUniform(KDRect r, KDColor c) {
  if (r.isEmpty()) return;
  uint16_t px = (uint16_t)c;
  uint8_t hi = (px >> 8) & 0xFF, lo = px & 0xFF;
  for (int j = 0; j < 512; j++) {
    sChunk[2 * j] = hi;
    sChunk[2 * j + 1] = lo;
  }
  int n = r.width() * r.height();
  SPI.beginTransaction(SPISettings(40000000, MSBFIRST, SPI_MODE0));
  tftWindow(r.x(), r.y(), r.width(), r.height());
  int i = 0;
  while (i < n) {
    int c = n - i;
    if (c > 512) c = 512;
    SPI.writeBytes(sChunk, (size_t)(2 * c));
    i += c;
  }
  tftEnd();
  SPI.endTransaction();
  sPushCount++; sPushPixels += (uint32_t)n;
  halStreamUniform(r.x(), r.y(), r.width(), r.height(), c);
}

void pullRect(KDRect r, KDColor * pixels) {
  // Lecture GRAM impossible (MISO non cable) : noir.
  int n = r.width() * r.height();
  for (int i = 0; i < n; i++) pixels[i] = KDColorBlack;
}

bool waitForVBlank() { return true; }

// Tests POST (hardware_test) : remplissage simple.
int displayUniformTilingSize10(KDColor c) {
  pushRectUniform(KDRect(0, 0, Width, Height), c);
  return 0;
}

int displayColoredTilingSize10() {
  for (int i = 0; i < 10; i++) {
    pushRectUniform(KDRect(i * 32, 0, 32, Height),
                    KDColor::RGB888(25 * i, 255 - 25 * i, 128));
  }
  return 0;
}

void POSTPushMulticolor(int rootNumberTiles, int tileSize) {
  (void)rootNumberTiles; (void)tileSize;
  displayColoredTilingSize10();
}

}
}
