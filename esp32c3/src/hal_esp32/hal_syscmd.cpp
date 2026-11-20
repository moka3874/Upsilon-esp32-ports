// HAL ESP32-C3 : commandes systeme WiFi / Bluetooth.
#include "hal_syscmd.h"
#include "hal_console.h"
#include <Arduino.h>
#include <WiFi.h>
#include <ion/wifi.h>
#include <ion/tiktok.h>
#include <escher.h>
#include <apps/i18n.h>
#include <apps/apps_container.h>
#include <string.h>
#include <stdio.h>

// Demande d'ouverture d'app (executee par la tache ion).
static volatile int sOpenAppRequest = -1;
int halSysCmdTakeOpenApp() {
  int v = sOpenAppRequest;
  sOpenAppRequest = -1;
  return v;
}

#define CMD_MARKER 0x06  // ACK : debut de ligne de commande (non jouee clavier)

static char sCmdBuf[160];
static int sCmdLen = 0;
static bool sCmdActive = false;      // on est en train de recevoir une ligne
static volatile bool sCmdReady = false;

bool halSysCmdFeed(uint8_t c) {
  if (!sCmdActive) {
    if (c == CMD_MARKER) {
      sCmdActive = true;
      sCmdLen = 0;
      return true;
    }
    return false;
  }
  if (c == '\r') return true;
  if (c == '\n' || sCmdLen >= (int)sizeof(sCmdBuf) - 1) {
    sCmdBuf[sCmdLen] = 0;
    sCmdActive = false;
    sCmdReady = true;  // sera execute par loop()
    return true;
  }
  sCmdBuf[sCmdLen++] = (char)c;
  return true;
}

// ---- WiFi / BLE ----
static const char * wifiAuthStr(wifi_auth_mode_t m) {
  switch (m) {
    case WIFI_AUTH_OPEN: return "open";
    case WIFI_AUTH_WEP: return "WEP";
    case WIFI_AUTH_WPA_PSK: return "WPA";
    case WIFI_AUTH_WPA2_PSK: return "WPA2";
    case WIFI_AUTH_WPA_WPA2_PSK: return "WPA/2";
    case WIFI_AUTH_WPA2_ENTERPRISE: return "WPA2-EAP";
    case WIFI_AUTH_WPA3_PSK: return "WPA3";
    case WIFI_AUTH_WPA2_WPA3_PSK: return "WPA2/3";
    default: return "?";
  }
}

static void cmdWifiScan() {
  Con.println("[wifi] start");
  Con.println("[wifi] (scan en cours...)");
  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  int n = WiFi.scanNetworks();
  Con.printf("[wifi] %d reseaux\r\n", n);
  for (int i = 0; i < n && i < 40; i++) {
    // Ligne machine : [wifi] ap <SSID>|<RSSI>|<CH>|<auth>
    Con.printf("[wifi] ap %s|%d|%d|%s\r\n", WiFi.SSID(i).c_str(),
               WiFi.RSSI(i), WiFi.channel(i), wifiAuthStr(WiFi.encryptionType(i)));
  }
  WiFi.scanDelete();
  // Reclaim la RAM WiFi si on n'est pas connecte (le scan alloue beaucoup).
  if (WiFi.status() != WL_CONNECTED) {
    WiFi.mode(WIFI_OFF);
  }
  Con.printf("[wifi] end heap=%d\r\n", ESP.getFreeHeap());
}

static void cmdWifiConnect(const char * ssid, const char * pass) {
  Con.printf("[wifi] connexion a '%s'...\r\n", ssid);
  bool ok = Ion::Wifi::connect(ssid, pass);
  if (ok) {
    Con.printf("[wifi] ok IP=%s\r\n", Ion::Wifi::ipAddress());
  } else {
    Con.printf("[wifi] echec connexion a %s\r\n", ssid);
  }
}

static void cmdWifiStatus() {
  wl_status_t s = WiFi.status();
  Con.printf("[wifi] status=%d mode=%d heap=%d\r\n",
             (int)s, (int)WiFi.getMode(), ESP.getFreeHeap());
  if (s == WL_CONNECTED) {
    Con.printf("[wifi] connecte SSID=%s IP=%s RSSI=%d\r\n",
               WiFi.SSID().c_str(), WiFi.localIP().toString().c_str(), WiFi.RSSI());
  }
}

static void cmdWifiOff() {
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
  Con.println("[wifi] coupe");
}

static bool sBleInited = false;

// Bluetooth : le seul stack dispo dans le SDK precompile est Bluedroid, qui
// reclame ~40 Ko de heap contigus. Avec Upsilon complet (pile ion + tas
// Poincare/stockage) il ne reste pas assez : l'init de Bluedroid fait
// "Malloc failed" puis plante. On le signale proprement au lieu de crasher.
static void cmdBtScan() {
  Con.println("[bt] start");
  Con.printf("[bt] heap=%d\r\n", ESP.getFreeHeap());
  Con.println("[bt] BLE indisponible : le stack Bluedroid exige ~40 Ko de heap");
  Con.println("[bt] contigus, insuffisant avec Upsilon complet sur ESP32-C3 (320 Ko).");
  Con.println("[bt] (utilisez une variante sans WiFi/Upsilon allegee, ou un S3 avec PSRAM)");
  Con.println("[bt] end");
}

void halBlePreInit() {}

static void cmdBtOff() {
  Con.println("[bt] rien a couper (BLE non initialise)");
}

static void cmdHelp() {
  Con.println("[cmd] wifi scan | wifi connect <ssid> <pass> | wifi status | wifi off");
  Con.println("[cmd] bt scan | bt off | help");
  Con.println("[cmd] les champs peuvent etre separes par 0x1F (SSID avec espaces)");
}

// Decoupe sur 0x1F si present, sinon sur les espaces. 4 champs max.
static int tokenize(const char * in, char fields[][65], int maxFields) {
  int n = 0;
  const char * p = in;
  while (*p == ' ' || *p == 0x1F) p++;
  while (*p && n < maxFields) {
    int i = 0;
    while (*p && *p != 0x1F && *p != ' ' && i < 64) fields[n][i++] = *p++;
    fields[n][i] = 0;
    n++;
    while (*p == ' ' || *p == 0x1F) p++;
  }
  return n;
}

static void execute(const char * cmd) {
  char f[4][65];
  int n = tokenize(cmd, f, 4);
  if (n == 0 || !strcmp(f[0], "help")) {
    cmdHelp();
    return;
  }
  if (!strcmp(f[0], "wifi")) {
    if (n >= 2 && !strcmp(f[1], "scan")) { cmdWifiScan(); return; }
    if (n >= 2 && !strcmp(f[1], "status")) { cmdWifiStatus(); return; }
    if (n >= 2 && !strcmp(f[1], "off")) { cmdWifiOff(); return; }
    if (n >= 2 && !strcmp(f[1], "connect")) {
      if (n >= 3) { cmdWifiConnect(f[2], n >= 4 ? f[3] : ""); return; }
      Con.println("[cmd] usage: wifi connect <ssid> [pass]");
      return;
    }
    Con.println("[cmd] usage: wifi scan|connect <ssid> <pass>|status|off");
    return;
  }
  if (!strcmp(f[0], "bt")) {
    if (n >= 2 && !strcmp(f[1], "scan")) { cmdBtScan(); return; }
    if (n >= 2 && !strcmp(f[1], "off")) { cmdBtOff(); return; }
    Con.println("[cmd] usage: bt scan | bt off");
    return;
  }
  if (!strcmp(f[0], "app")) {  // diagnostic : nom de l'app active
    App * a = Container::activeApp();
    if (a) {
      Con.printf("[app] id=%d name='%s' upper='%s'\r\n",
                 (int)a->snapshot()->descriptor()->name(),
                 I18n::translate(a->snapshot()->descriptor()->name()),
                 I18n::translate(a->snapshot()->descriptor()->upperName()));
    } else {
      Con.println("[app] (aucune)");
    }
    return;
  }
  if (!strcmp(f[0], "open") && n >= 2) {  // diagnostic : ouvrir l'app n
    sOpenAppRequest = atoi(f[1]);
    Con.printf("[open] demande index %d\r\n", sOpenAppRequest);
    return;
  }
  if (!strcmp(f[0], "tk")) {  // etat de l'app TikTok (pour tiktok.py)
    Con.println(Ion::TikTok::active() ? "[tk] start" : "[tk] stop");
    return;
  }
  if (!strcmp(f[0], "apps")) {  // liste les apps
    AppsContainer * c = AppsContainer::sharedAppsContainer();
    if (c) {
      for (int i = 0; i < c->numberOfApps(); i++) {
        App::Snapshot * s = c->appSnapshotAtIndex(i);
        Con.printf("[apps] %d = %s\r\n", i, I18n::translate(s->descriptor()->name()));
      }
    }
    return;
  }
  Con.printf("[cmd] inconnue: '%s' (help)\r\n", f[0]);
}

void halSysCmdPoll() {
  if (!sCmdReady) return;
  sCmdReady = false;
  char local[160];
  memcpy(local, sCmdBuf, sizeof(local));
  local[sizeof(local) - 1] = 0;
  execute(local);
}
