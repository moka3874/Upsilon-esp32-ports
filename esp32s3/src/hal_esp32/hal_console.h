// HAL ESP32-S3 : console USB-Serial/JTAG en FIFO DIRECT (LL).
// Même périphérique USB-Serial/JTAG que l'ESP32-C3 (même IP dans le silicon).
// On N'INSTALLE PAS le driver IDF : son ring + ISR differait l'emission de
// ~2 s (le FIFO n'etait pompe qu'au prochain log). On ecrit directement dans
// le FIFO hardware, exactement comme ets_printf (prouve immediat).
// Sur ESP32-S3-DevKitC-1, ce port est le connecteur "USB" (GPIO19/20),
// PAS le connecteur "COM/UART" (pont CH343 sur UART0).
#pragma once
#include <Arduino.h>
// Upsilon (Ion::Battery::Charge::LOW, etc.) entre en collision avec les
// macros Arduino (LOW/HIGH/INPUT/OUTPUT...). On capture les valeurs puis
// on supprime les macros AVANT tout header Ion.
static constexpr int kGpioLow = LOW;
static constexpr int kGpioHigh = HIGH;
static constexpr int kGpioInput = INPUT;
static constexpr int kGpioOutput = OUTPUT;
static constexpr int kGpioInputPullup = INPUT_PULLUP;
#ifdef LOW
#undef LOW
#endif
#ifdef HIGH
#undef HIGH
#endif
#ifdef INPUT
#undef INPUT
#endif
#ifdef OUTPUT
#undef OUTPUT
#endif
#ifdef INPUT_PULLUP
#undef INPUT_PULLUP
#endif
#ifdef min
#undef min
#endif
#ifdef max
#undef max
#endif
#include <string.h>
#include <stdarg.h>
#include "hal/usb_serial_jtag_ll.h"

struct ConClass {
  void begin(unsigned long baud = 115200) {
    // Rien a installer : le peripherique USB-Serial/JTAG est deja actif
    // (console ROM). On parle au FIFO directement.
    (void)baud;
  }

  // Ecriture FIFO directe, bloquante jusqu'a emission (ou ~200 ms max).
  void writeRaw(const void * data, size_t len) {
    const uint8_t * p = (const uint8_t *)data;
    size_t i = 0;
    uint32_t t0 = millis();
    while (i < len) {
      if (usb_serial_jtag_ll_txfifo_writable()) {
        size_t c = len - i;
        if (c > 64) c = 64;
        int w = usb_serial_jtag_ll_write_txfifo(p + i, (uint32_t)c);
        if (w > 0) {
          usb_serial_jtag_ll_txfifo_flush();
          i += (size_t)w;
          continue;
        }
      }
      if (millis() - t0 > 200) break;  // securite anti-blocage
      delayMicroseconds(50);
    }
  }
  void writeRawBlocking(const void * data, size_t len) { writeRaw(data, len); }

  size_t write(uint8_t c) { writeRaw(&c, 1); return 1; }
  size_t write(const uint8_t * b, size_t n) { writeRaw(b, n); return n; }
  void print(const char * s) { writeRaw(s, strlen(s)); }
  void print(const __FlashStringHelper * s) {
    char tmp[128]; size_t n = strlen_P((const char *)s);
    if (n >= sizeof(tmp)) n = sizeof(tmp) - 1;
    memcpy_P(tmp, (const char *)s, n); tmp[n] = 0; writeRaw(tmp, n);
  }
  void println() { writeRaw("\r\n", 2); }
  void println(const char * s) { print(s); println(); }
  void println(const __FlashStringHelper * s) { print(s); println(); }
  void print(char c) { write(c); }
  // NOTE : uniquement %f (newlib soft-float bloque sur %g/%e).
  void printf(const char * fmt, ...) {
    char buf[256]; va_list ap; va_start(ap, fmt);
    int n = vsnprintf(buf, sizeof(buf), fmt, ap); va_end(ap);
    if (n > 0) writeRaw(buf, (size_t)((n < (int)sizeof(buf)) ? n : sizeof(buf)));
  }

  int available() { return usbAvail(); }

  int usbAvail() {
    pollUsb();
    return (int)sUsbLen;
  }

  int read() {
    if (sUsbLen) {
      uint8_t c = sUsbBuf[0];
      memmove(sUsbBuf, sUsbBuf + 1, --sUsbLen);
      return c;
    }
    return -1;
  }

  int readBlocking() {
    for (;;) {
      pollUsb();
      if (sUsbLen) return read();
      delay(2);
    }
  }

  // Lit exactement n octets (bloquant, avec timeout). Utilise pour les trames
  // video binaires : vide d'abord le tampon, puis pompe le FIFO par gros blocs.
  bool readInto(uint8_t * dst, size_t n, uint32_t timeoutMs) {
    size_t got = 0;
    uint32_t t0 = millis();
    while (got < n) {
      if (sUsbLen > 0) {
        size_t c = sUsbLen;
        if (c > n - got) c = n - got;
        memcpy(dst + got, sUsbBuf, c);
        memmove(sUsbBuf, sUsbBuf + c, sUsbLen - c);
        sUsbLen -= c;
        got += c;
        continue;
      }
      if (usb_serial_jtag_ll_rxfifo_data_available()) {
        uint8_t tmp[128];
        size_t want = n - got;
        if (want > sizeof(tmp)) want = sizeof(tmp);
        int r = usb_serial_jtag_ll_read_rxfifo(tmp, (uint32_t)want);
        if (r > 0) { memcpy(dst + got, tmp, (size_t)r); got += (size_t)r; continue; }
      }
      if (millis() - t0 > timeoutMs) return false;
      delayMicroseconds(100);
    }
    return true;
  }

  void pollUsb() {
    while (sUsbLen < sizeof(sUsbBuf) &&
           usb_serial_jtag_ll_rxfifo_data_available()) {
      uint8_t tmp[64];
      size_t room = sizeof(sUsbBuf) - sUsbLen;
      uint32_t want = room > sizeof(tmp) ? sizeof(tmp) : (uint32_t)room;
      int r = usb_serial_jtag_ll_read_rxfifo(tmp, want);
      if (r <= 0) break;
      memcpy(sUsbBuf + sUsbLen, tmp, (size_t)r);
      sUsbLen += (size_t)r;
    }
  }

  uint8_t sUsbBuf[128] = {0};
  size_t sUsbLen = 0;
};

extern ConClass Con;
