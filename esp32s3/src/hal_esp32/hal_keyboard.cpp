// HAL ESP32-S3 : Ion::Keyboard::scan.
// Entrees :
//  1. clavier matrice physique NumWorks 9x6 (cf. NumWorks_pins_touches.csv)
//  2. port serie USB (un caractere = une touche)
//  3. bouton BOOT (GPIO0 sur ESP32-S3, comme sur le C3 : pull-up interne,
//     actif a l'etat bas) maintenu = EXE.
// Octet 0x1F (Unit Separator) = demande de screenshot ASCII (consomme ici).
#include "hal_console.h"
#include "hal_display.h"
#include "hal_poinctest.h"
#include "hal_storagetest.h"
#include "hal_stream.h"
#include "hal_syscmd.h"
#include <ion/keyboard.h>
#include <ion/wifi.h>
#include <apps/apps_container.h>
#include <Arduino.h>

#define BOOT_BUTTON_GPIO 0

// ------------------------------------------------------------------
// Clavier matrice physique NumWorks (cf. NumWorks_pins_touches.csv).
// Le connecteur clavier expose 15 broches : broches 1..9 = nets de ligne
// ROW_A..ROW_I, broches 10..15 = nets de colonne COL_1..COL_6.
// Les GPIO 8..12 sont occupés par l'écran ST7789 (RST/DC/CS/MOSI/SCLK)
// et GPIO19/20 par l'USB natif : les nets sont reportés sur des GPIO
// S3 libres, table ci-dessous (à recabler si la carte diffère).
//
//   Net    Broche connecteur   GPIO ESP32-S3   Role
//   ROW_A  1                   1               sortie (balayage)
//   ROW_B  2                   2               sortie
//   ROW_C  3                   4               sortie
//   ROW_D  4                   5               sortie
//   ROW_E  5                   6               sortie
//   ROW_F  6                   7               sortie
//   ROW_G  7                   41              sortie
//   ROW_H  8                   42              sortie
//   ROW_I  9                   47              sortie
//   COL_1  10                  13              entrée pull-up
//   COL_2  11                  14              entrée pull-up
//   COL_3  12                  15              entrée pull-up
//   COL_4  13                  16              entrée pull-up
//   COL_5  14                  17              entrée pull-up
//   COL_6  15                  18              entrée pull-up
//
// Balayage : la ligne active est pilotée à 0 (repos à 1), les colonnes
// restent tirées à 1 par le pull-up interne ; une touche pressée tire
// la colonne à 0. Debounce : une touche n'est validée que si elle est
// vue lors des 2 derniers balayages (intersection des 2 états).
// ------------------------------------------------------------------
static const uint8_t kRowGpio[9] = { 1, 2, 4, 5, 6, 7, 41, 42, 47 };  // ROW_A..ROW_I
static const uint8_t kColGpio[6] = { 13, 14, 15, 16, 17, 18 };        // COL_1..COL_6

// Table matrice -> Ion::Keyboard::Key (layout B3 : Home=B1, OnOff=B3),
// recopiée à l'identique de la colonne "Touche" du CSV :
//   A1..A6  : fleches + OK + Back      B1/B3 : Home / OnOff
//   C1..C6  : Shift..Backspace         D1..D6 : Exp, Ln, Log, i, comma, x^y
//   E1..E6  : sin..x2                  F1..F5 : 7 8 9 ( )
//   G1..G5  : 4 5 6 x /                H1..H5 : 1 2 3 + -
//   I1..I5  : 0 . EE Ans EXE           (cases vides = Key::None)
static const Ion::Keyboard::Key kMatrixKeys[9][6] = {
  { Ion::Keyboard::Key::Left,   Ion::Keyboard::Key::Up,     Ion::Keyboard::Key::Down,     Ion::Keyboard::Key::Right,          Ion::Keyboard::Key::OK,                 Ion::Keyboard::Key::Back          },  // ROW_A
  { Ion::Keyboard::Key::Home,   Ion::Keyboard::Key::None,   Ion::Keyboard::Key::OnOff,    Ion::Keyboard::Key::None,           Ion::Keyboard::Key::None,               Ion::Keyboard::Key::None          },  // ROW_B
  { Ion::Keyboard::Key::Shift,  Ion::Keyboard::Key::Alpha,  Ion::Keyboard::Key::XNT,      Ion::Keyboard::Key::Var,            Ion::Keyboard::Key::Toolbox,            Ion::Keyboard::Key::Backspace     },  // ROW_C
  { Ion::Keyboard::Key::Exp,    Ion::Keyboard::Key::Ln,     Ion::Keyboard::Key::Log,      Ion::Keyboard::Key::Imaginary,      Ion::Keyboard::Key::Comma,              Ion::Keyboard::Key::Power         },  // ROW_D
  { Ion::Keyboard::Key::Sine,   Ion::Keyboard::Key::Cosine, Ion::Keyboard::Key::Tangent,  Ion::Keyboard::Key::Pi,             Ion::Keyboard::Key::Sqrt,               Ion::Keyboard::Key::Square        },  // ROW_E
  { Ion::Keyboard::Key::Seven,  Ion::Keyboard::Key::Eight,  Ion::Keyboard::Key::Nine,     Ion::Keyboard::Key::LeftParenthesis,Ion::Keyboard::Key::RightParenthesis,   Ion::Keyboard::Key::None          },  // ROW_F
  { Ion::Keyboard::Key::Four,   Ion::Keyboard::Key::Five,   Ion::Keyboard::Key::Six,      Ion::Keyboard::Key::Multiplication, Ion::Keyboard::Key::Division,           Ion::Keyboard::Key::None          },  // ROW_G
  { Ion::Keyboard::Key::One,    Ion::Keyboard::Key::Two,    Ion::Keyboard::Key::Three,    Ion::Keyboard::Key::Plus,           Ion::Keyboard::Key::Minus,              Ion::Keyboard::Key::None          },  // ROW_H
  { Ion::Keyboard::Key::Zero,   Ion::Keyboard::Key::Dot,    Ion::Keyboard::Key::EE,       Ion::Keyboard::Key::Ans,            Ion::Keyboard::Key::EXE,                Ion::Keyboard::Key::None          },  // ROW_I
};

// Un balayage complet de la matrice (9 lignes x 6 colonnes).
static void matrixSweep(uint64_t * bits) {
  for (int r = 0; r < 9; r++) {
    digitalWrite(kRowGpio[r], kGpioLow);   // ligne active
    delayMicroseconds(15);                 // stabilisation pull-up
    for (int c = 0; c < 6; c++) {
      if (digitalRead(kColGpio[c]) == kGpioLow) {
        Ion::Keyboard::Key k = kMatrixKeys[r][c];
        if (k != Ion::Keyboard::Key::None) {
          *bits |= (uint64_t)1 << (uint8_t)k;
        }
      }
    }
    digitalWrite(kRowGpio[r], kGpioHigh);  // ligne désactivée (repos)
  }
}

// Etat matrice débounce : intersection des 2 derniers balayages.
static uint64_t sMatrixLast = 0;
static uint64_t sMatrixLogged = 0;
static uint64_t matrixScanDebounced() {
  uint64_t cur = 0;
  matrixSweep(&cur);
  uint64_t stable = sMatrixLast & cur;
  sMatrixLast = cur;
  return stable;
}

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
  // Matrice clavier NumWorks : lignes en sortie (repos a 1), colonnes en
  // entrees tirees a 1 par le pull-up interne (touche pressee = colonne a 0).
  for (int r = 0; r < 9; r++) {
    pinMode(kRowGpio[r], kGpioOutput);
    digitalWrite(kRowGpio[r], kGpioHigh);
  }
  for (int c = 0; c < 6; c++) {
    pinMode(kColGpio[c], kGpioInputPullup);
  }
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
  // Clavier matrice physique : état débounce (vu sur 2 balayages).
  uint64_t m = matrixScanDebounced();
  if (sVerbose && m != sMatrixLogged) {
    Con.printf("[kbd] matrice 0x%llX\r\n", (unsigned long long)m);
    sMatrixLogged = m;
  }
  if (m) {
    // Fusion matrice + USB/BOOT (State : pas d'operator|=).
    state = State((uint64_t)state | m);
  }
  return state;
}

}
}
