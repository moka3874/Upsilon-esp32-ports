// HAL ESP32-C3 : Ion::Keyboard::scan.
// Entrees : port serie USB (un caractere = une touche) + bouton BOOT (GPIO9 = EXE).
// Octet 0x1F (Unit Separator) = demande de screenshot ASCII (consomme ici).
#include "hal_console.h"
#include "hal_display.h"
#include "hal_poinctest.h"
#include "hal_storagetest.h"
#include "hal_stream.h"
#include "hal_syscmd.h"
#include <ion/keyboard.h>
#include <ion/wifi.h>
#include <ion/tiktok.h>
#include <apps/apps_container.h>
#include <Arduino.h>

#define BOOT_BUTTON_GPIO 9

// Demande d'ouverture d'app (definie dans hal_syscmd.cpp, portee globale).
int halSysCmdTakeOpenApp();

// File de touches (presse-relache sur un seul scan).
static Ion::Keyboard::Key sQueue[32];
static uint32_t sQueueRx[32];
static int sQueueHead = 0, sQueueTail = 0;

static void pushKey(Ion::Keyboard::Key k) {
  int next = (sQueueTail + 1) % 32;
  if (next != sQueueHead) {
    sQueue[sQueueTail] = k;
    sQueueRx[sQueueTail] = millis();
    sQueueTail = next;
  }
}

// Sequence d'echappement ANSI (fleches) : machine a etats minimale.
static int sEscState = 0;  // 0=normal, 1=ESC vu, 2=ESC[ vu
static uint32_t sEscTime = 0;

// Verbose : log calculatrice (touches) sur serie. Bascule par 0x1D.
static bool sVerbose = false;

// Saisie de texte (mot de passe WiFi) : 0x05 puis les caracteres jusqu'a \n.
namespace Ion { namespace Events { void halInjectTextChar(char c); void halInjectSpecialEvent(int id); } }
static bool sTextMode = false;

static void feedByte(uint8_t c) {
  using K = Ion::Keyboard::Key;
  if (sTextMode) {
    if (c == '\n') {
      sTextMode = false;
    } else if (c != '\r') {
      Ion::Events::halInjectTextChar((char)c);
    }
    return;
  }
  if (c == 0x05) {  // debut saisie texte
    sTextMode = true;
    return;
  }
// Saisie de texte (mot de passe WiFi) : caracteres transmis tels quels.
  if (Ion::Wifi::textEntryActive()) {
    if (c == 0x04) {  // bascule "afficher le mot de passe"
      Ion::Events::halInjectSpecialEvent((int)Ion::Events::Var.id());
      return;
    }
    if (c >= 32 && c <= 126) {
      Ion::Events::halInjectTextChar((char)c);
      return;
    }
  }
  // Commandes systeme (WiFi/BLE) : 0x06 + "....\n" (non jouees clavier).
  if (halSysCmdFeed(c)) return;
  if (c == 0x1D) {
    sVerbose = !sVerbose;
    Con.println(sVerbose ? "[hal] verbose ON" : "[hal] verbose OFF");
    return;
  }
  if (c == 0x1E) { halPoincareSelfTest(); return; }  // self-test moteur exact
  if (c == 0x1C) { halStorageSelfTest(); return; }  // self-test stockage
  if (c == 0x1A) {  // streaming ecran web ON (+resync), idempotent
    halStreamSet(true);
    Con.println("[hal] stream ON");
    return;
  }
  if (c == 0x18) {  // streaming ecran web OFF
    halStreamSet(false);
    Con.println("[hal] stream OFF");
    return;
  }
  if (c == 0x16) {  // bascule résolution stream 160x120 <-> 320x240 (+resync)
    halStreamSetLowRes(!halStreamLowRes());
    Con.println(halStreamLowRes() ? "[hal] stream 160x120" : "[hal] stream 320x240");
    return;
  }
  if (c == 0x19) { halStreamRefresh(); return; }  // resync ecran web
  if (c == 0x1F) { halDisplayStats(); return; }      // stats display
  if (c == 0x13 || c == 0x14) {  // trame video TikTok (0x13=RGB565, 0x14=RGB332)
    extern void halTikTokReceiveFrame(bool rgb332);
    if (Ion::TikTok::active()) {
      halTikTokReceiveFrame(c == 0x14);
    }
    return;
  }
  if (sEscState == 1) {
    if (c == '[') { sEscState = 2; sEscTime = millis(); return; }
    // ESC seul -> Back. Le caractere courant est traite normalement.
    sEscState = 0;
    pushKey(K::Back);
  }
  if (sEscState == 2) {
    sEscState = 0;
    switch (c) {
      case 'A': pushKey(K::Up); return;
      case 'B': pushKey(K::Down); return;
      case 'C': pushKey(K::Right); return;
      case 'D': pushKey(K::Left); return;
      default: break;  // sequence inconnue : ignoree
    }
    return;
  }
  switch (c) {
    case 27: sEscState = 1; sEscTime = millis(); return;
    case '\r': case '\n': pushKey(K::EXE); return;
    case 8: case 127: pushKey(K::Backspace); return;
    case '\t': pushKey(K::Shift); return;
    case ' ': pushKey(K::OK); return;
    case '0': pushKey(K::Zero); return;
    case '1': pushKey(K::One); return;
    case '2': pushKey(K::Two); return;
    case '3': pushKey(K::Three); return;
    case '4': pushKey(K::Four); return;
    case '5': pushKey(K::Five); return;
    case '6': pushKey(K::Six); return;
    case '7': pushKey(K::Seven); return;
    case '8': pushKey(K::Eight); return;
    case '9': pushKey(K::Nine); return;
    case '.': pushKey(K::Dot); return;
    case ',': pushKey(K::Comma); return;
    case '+': pushKey(K::Plus); return;
    case '-': pushKey(K::Minus); return;
    case '*': pushKey(K::Multiplication); return;
    case '/': pushKey(K::Division); return;
    case '^': pushKey(K::Power); return;
    case '(': pushKey(K::LeftParenthesis); return;
    case ')': pushKey(K::RightParenthesis); return;
    case '!': pushKey(K::EE); return;  // EE (exposant) ~ '!'
    case '=': pushKey(K::EXE); return;  // '=' direct = EXE est pratique
    case 'a': case 'A': pushKey(K::Alpha); return;
    case 's': case 'S': pushKey(K::Shift); return;
    case 'h': case 'H': pushKey(K::Home); return;
    case 'b': pushKey(K::Back); return;
    case 'o': case 'O': pushKey(K::OnOff); return;
    case 'x': case 'X': pushKey(K::XNT); return;
    case 'v': case 'V': pushKey(K::Var); return;
    case 't': case 'T': pushKey(K::Toolbox); return;
    case 'e': case 'E': pushKey(K::Exp); return;
    case 'l': case 'L': pushKey(K::Ln); return;
    case 'g': pushKey(K::Log); return;
    case 'i': case 'I': pushKey(K::Imaginary); return;
    case 'n': pushKey(K::Sine); return;
    case 'c': pushKey(K::Cosine); return;
    case 'd': pushKey(K::Tangent); return;
    case 'p': case 'P': pushKey(K::Pi); return;
    case 'r': case 'R': pushKey(K::Sqrt); return;
    case 'q': case 'Q': pushKey(K::Square); return;
    case 'w': case 'W': pushKey(K::Ans); return;
    default: break;  // ignore
  }
}

void halKeyboardInit() {
  pinMode(BOOT_BUTTON_GPIO, kGpioInputPullup);
}

namespace Ion {
namespace Keyboard {

State scan() {
  // Demande d'ouverture d'app (diagnostic "open <n>"), executee dans la tache ion.
  int openIdx = ::halSysCmdTakeOpenApp();
  if (openIdx >= 0) {
    AppsContainer * c = AppsContainer::sharedAppsContainer();
    if (c && openIdx < c->numberOfApps()) {
      c->switchTo(c->appSnapshotAtIndex(openIdx));
    }
  }
  // Timeout ESC incomplet -> Back.
  if (sEscState != 0 && millis() - sEscTime > 60) {
    sEscState = 0;
    pushKey(Key::Back);
  }
  // Vider l'USB serie vers la file de touches.
  Con.pollUsb();
  int r;
  while ((r = Con.read()) >= 0) {
    if (sVerbose) Con.printf("[rx %u] 0x%02X\r\n", millis(), (unsigned)r);
    feedByte((uint8_t)r);
  }
  State state;
  // Touche en file : appuyee pour ce scan uniquement (front montant).
  if (sQueueHead != sQueueTail) {
    Ion::Keyboard::Key k = sQueue[sQueueHead];
    uint32_t rxm = sQueueRx[sQueueHead];
    if (sVerbose) Con.printf("[key %u] %d (rx+%u ms)\r\n", millis(), (int)k, millis() - rxm);
    state.setKey(k);
    sQueueHead = (sQueueHead + 1) % 32;
  }
  // Bouton BOOT maintenu = EXE.
  if (digitalRead(BOOT_BUTTON_GPIO) == kGpioLow) {
    state.setKey(Key::EXE);
  }
  return state;
}

}
}
