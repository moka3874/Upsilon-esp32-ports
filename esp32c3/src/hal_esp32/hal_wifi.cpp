// HAL ESP32-C3 : Ion::Wifi (scan / connexion) pour l'ecran Settings.
#include "hal_console.h"  // d'abord : capture+undefined les macros Arduino (LOW...)
#include <ion/wifi.h>
#include <WiFi.h>
#include <Arduino.h>
#include <apps/apps_container.h>
#include <string.h>
#include <stdio.h>

namespace Ion {
namespace Wifi {

// Indique au HAL clavier que les caracteres doivent etre transmis tels quels
// (saisie de mot de passe).
static bool sTextEntry = false;

void setTextEntry(bool on) { sTextEntry = on; }
bool textEntryActive() { return sTextEntry; }

void refreshScreen() {
  AppsContainer * c = AppsContainer::sharedAppsContainer();
  if (c) {
    c->redrawWindow(true);
  }
}

int scan(char * ssids, int8_t * rssi, uint8_t * secured, int maxNetworks) {
  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  int n = WiFi.scanNetworks();
  if (n < 0) {
    n = 0;
  }
  int count = 0;
  for (int i = 0; i < n && count < maxNetworks; i++) {
    char * dst = ssids + count * MaxSSIDLength;
    strncpy(dst, WiFi.SSID(i).c_str(), MaxSSIDLength - 1);
    dst[MaxSSIDLength - 1] = 0;
    rssi[count] = (int8_t)WiFi.RSSI(i);
    secured[count] = (WiFi.encryptionType(i) != WIFI_AUTH_OPEN) ? 1 : 0;
    count++;
  }
  WiFi.scanDelete();
  // Reclaim la RAM WiFi si on n'est pas connecte (Upsilon en a besoin).
  if (WiFi.status() != WL_CONNECTED) {
    WiFi.mode(WIFI_OFF);
  }
  return count;
}

bool connect(const char * ssid, const char * password) {
  if (!ssid || !ssid[0]) {
    return false;
  }
  Con.printf("[wifi] connexion a '%s'...\r\n", ssid);
  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);
  /* Correctif ESP32-C3 : l'adaptation d'antenne est souvent defectueuse et la
   * pleine puissance TX fait echouer l'authentification (AUTH_EXPIRE). Baisser
   * la puissance TX rend la connexion fiable. On essaie plusieurs paliers. */
  const wifi_power_t powers[] = {WIFI_POWER_8_5dBm, WIFI_POWER_11dBm,
                                 WIFI_POWER_15dBm, WIFI_POWER_19_5dBm};
  for (int attempt = 0; attempt < 4; attempt++) {
    WiFi.setTxPower(powers[attempt]);
    WiFi.disconnect();
    delay(50);
    WiFi.begin(ssid, (password && password[0]) ? password : nullptr);
    uint32_t t0 = millis();
    while (millis() - t0 < 12000 && WiFi.status() != WL_CONNECTED) {
      delay(200);
    }
    if (WiFi.status() == WL_CONNECTED) {
      Con.printf("[wifi] OK IP=%s RSSI=%d (TX=%d)\r\n",
                 WiFi.localIP().toString().c_str(), WiFi.RSSI(), (int)powers[attempt]);
      refreshScreen();  // met a jour l'icone WiFi de la barre de titre
      return true;
    }
    Con.printf("[wifi] essai TX=%d echoue\r\n", (int)powers[attempt]);
  }
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
  Con.printf("[wifi] ECHEC - verifiez mot de passe / signal / securite\r\n");
  return false;
}

bool isConnected() { return WiFi.status() == WL_CONNECTED; }

const char * ipAddress() {
  static char buf[20];
  if (!isConnected()) {
    buf[0] = 0;
    return buf;
  }
  snprintf(buf, sizeof(buf), "%s", WiFi.localIP().toString().c_str());
  return buf;
}

void disconnect() {
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
}

}
}
