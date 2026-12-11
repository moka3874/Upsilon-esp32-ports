// HAL ESP32-S3 : tout le reste du HAL Ion.
// Backlight / Battery / LED (NeoPixel GPIO48 sur DevKitC-1) / Power / RTC / Clipboard /
// USB (non connecte) / Board / Telemetry / ExamMode / versions / slot info.
#include "hal_console.h"
#include <ion/backlight.h>
#include <ion/battery.h>
#include <ion/led.h>
#include <ion/power.h>
#include <ion/rtc.h>
#include <ion/clipboard.h>
#include <ion/usb.h>
#include <ion/board.h>
#include <ion/telemetry.h>
#include <ion/exam_mode.h>
#include <ion/events.h>
#include <ion.h>
#include <Arduino.h>
#include <string.h>
#include "esp_system.h"

namespace Ion {
namespace Backlight {

static uint8_t sBrightness = MaxBrightness;
static bool sInitialized = false;

void init() { sInitialized = true; }
bool isInitialized() { return sInitialized; }
void shutdown() {}
void setBrightness(uint8_t b) { sBrightness = b; }
uint8_t brightness() { return sBrightness; }

}
}

namespace Ion {
namespace Battery {

bool isCharging() { return false; }
Charge level() { return Charge::FULL; }
float voltage() { return 4.0f; }

}
}

namespace Ion {
namespace LED {

static KDColor sColor = KDColorBlack;

KDColor getColor() { return sColor; }

void setColor(KDColor c) {
  sColor = c;
  // NeoPixel RGB integree (GPIO48 sur ESP32-S3-DevKitC-1 ; RGB_BUILTIN
  // suit la variante de carte definie par le core Arduino).
  neopixelWrite(RGB_BUILTIN, c.red(), c.green(), c.blue());
}

void setBlinking(uint16_t periodInMilliseconds, float dutyCycle) {
  (void)periodInMilliseconds; (void)dutyCycle;
  // Clignotement non implemente : couleur fixe.
}

KDColor updateColorWithPlugAndCharge() { return sColor; }

}
}

namespace Ion {
namespace Power {

void suspend(bool checkIfOnOffKeyReleased) {
  (void)checkIfOnOffKeyReleased;
  // Pas de vrai standby via serie : petite pause, l'UI reste pilotee.
  delay(200);
}

void standby() { delay(200); }

}
}

namespace Ion {
namespace RTC {

static Mode sMode = Mode::Disabled;
static DateTime sBase = {0, 0, 12, 1, 1, 2024, 0};  // 01/01/2024 12:00 (lundi)
static uint64_t sBaseMillis = 0;
static bool sHasBase = false;

void setMode(Mode mode) { sMode = mode; }
Mode mode() { return sMode; }

void setDateTime(DateTime dateTime) {
  sBase = dateTime;
  sBaseMillis = millis();
  sHasBase = true;
}

DateTime dateTime() {
  if (!sHasBase) return sBase;
  uint64_t elapsed = (millis() - sBaseMillis) / 1000;
  DateTime dt = sBase;
  dt.tm_sec += (int)(elapsed % 60);
  dt.tm_min += (int)((elapsed / 60) % 60);
  dt.tm_hour += (int)((elapsed / 3600) % 24);
  // (jours/mois/annee non avances : suffisant pour l'horloge de l'UI)
  return dt;
}

}
}

namespace Ion {
namespace Clipboard {

static char sBuffer[2048] = {0};

void write(const char * text) {
  if (!text) { sBuffer[0] = 0; return; }
  strncpy(sBuffer, text, sizeof(sBuffer) - 1);
  sBuffer[sizeof(sBuffer) - 1] = 0;
}

const char * read() { return sBuffer[0] ? sBuffer : nullptr; }

}
}

namespace Ion {
namespace USB {

bool isPlugged() { return false; }
bool isEnumerated() { return false; }
void clearEnumerationInterrupt() {}
void DFU(bool exitWithKeyboard, void * data) {
  (void)exitWithKeyboard; (void)data;
  Con.println("[usb] DFU non supporte sur ESP32-S3, redemarrage.");
  delay(500);
  ESP.restart();
}
void enable() {}
void disable() {}

}
}

namespace Ion {
namespace Board {

void lockUnlockedPCBVersion() {}

}
}

namespace Ion {
namespace Telemetry {

void reportScreen(const char * screenName) { (void)screenName; }
void reportEvent(const char * category, const char * action, const char * label) {
  (void)category; (void)action; (void)label;
}

}
}

namespace Ion {
namespace ExamMode {

static uint8_t sExamMode = 0;

uint8_t FetchExamMode() { return sExamMode; }
void IncrementExamMode(uint8_t delta) { sExamMode += delta; }

}
}

namespace Ion {

const char * serialNumber() {
  static char sn[13] = {0};
  if (!sn[0]) {
    uint64_t mac = ESP.getEfuseMac();
    snprintf(sn, sizeof(sn), "%012llX", (unsigned long long)mac);
  }
  return sn;
}

const volatile char * username() { return "Moka"; }
const char * softwareVersion() { return EPSILON_VERSION; }
const char * upsilonVersion() { return UPSILON_VERSION; }
const char * omegaVersion() { return OMEGA_VERSION; }
const char * patchLevel() { return "esp32s3"; }
const char * fccId() { return ""; }
const char * pcbVersion() { return "ESP32-S3"; }

void updateSlotInfo() {
  // Pas de slots bootloader sur ESP32-S3 : rien a faire.
}

const uint32_t * externalAppsFlashStart() { return nullptr; }
const void * storageAddress() { return nullptr; }

uint32_t random() { return esp_random(); }

bool stackSafe() { return true; }

// CRC32 logiciel (cf. ion/src/simulator/shared/crc32.cpp).
static uint32_t crc32Helper(const uint8_t * data, size_t length, bool wordAccess) {
  size_t uint32ByteLength = sizeof(uint32_t) / sizeof(uint8_t);
  uint32_t crc = 0xFFFFFFFF;
  size_t byteLength = (wordAccess ? length * uint32ByteLength : length);
  size_t wordLength = byteLength / uint32ByteLength;
  for (size_t i = 0; i < wordLength; i++) {
    for (int j = (int)uint32ByteLength - 1; j >= 0; j--) {
      crc = crc32EatByte(crc, data[i * uint32ByteLength + j]);
    }
  }
  for (size_t i = wordLength * uint32ByteLength; i < byteLength; i++) {
    crc = crc32EatByte(crc, data[i]);
  }
  return crc;
}

uint32_t crc32Word(const uint32_t * data, size_t length) {
  return crc32Helper(reinterpret_cast<const uint8_t *>(data), length, true);
}

uint32_t crc32Byte(const uint8_t * data, size_t length) {
  return crc32Helper(data, length, false);
}

namespace Events {

// File de texte externe (pour la saisie de mot de passe WiFi via le port
// serie / la cle USB). Les caracteres sont injectes comme des evenements
// ExternalText, que les champs de saisie consomment.
static char sExtText[4] = {0};
static char sExtQueue[128];
static int sExtHead = 0, sExtTail = 0;
static int sSpecialEvent = -1;  // evenement special en attente (ex: Var)

void halInjectTextChar(char c) {
  int next = (sExtTail + 1) % (int)sizeof(sExtQueue);
  if (next != sExtHead) {
    sExtQueue[sExtTail] = c;
    sExtTail = next;
  }
}

void halInjectSpecialEvent(int id) { sSpecialEvent = id; }

Event getPlatformEvent() {
  if (sSpecialEvent >= 0) {
    int id = sSpecialEvent;
    sSpecialEvent = -1;
    return Event(id);
  }
  if (sExtHead != sExtTail) {
    sExtText[0] = sExtQueue[sExtHead];
    sExtHead = (sExtHead + 1) % (int)sizeof(sExtQueue);
    sExtText[1] = 0;
    return ExternalText;
  }
  return None;
}

void didPressNewKey() {}

const char * Event::text() const {
  if (*this == ExternalText) {
    return sExtText;
  }
  return defaultText();
}

}

// Archive externe (branche non-DEVICE) : entree factice, pas d'apps NWA
// embarquees pour l'instant. Le symbole est exige au link par archive.cpp.
extern "C" void extapp_main(void) {}

}
