// Upsilon complet pour ESP32-C3 — point d'entree.
// Initialise le HAL Ion (console USB-Serial/JTAG, display, clavier)
// puis lance le VRAI ion_main d'Upsilon (apps, Poincare, Python)
// dans une tache FreeRTOS dediee (32 Ko de pile, comme le device).
#include <Arduino.h>
#include "hal_esp32/hal_console.h"
#include "hal_esp32/hal_display.h"
#include "hal_esp32/hal_syscmd.h"
#include <ion.h>

void halKeyboardInit();

static void ionTask(void * arg) {
  (void)arg;
  ion_main(0, nullptr);
  // ion_main ne revient jamais ; au cas ou, boucle d'attente.
  for (;;) { delay(1000); }
}

void setup() {
  Con.begin(115200);
  delay(300);
  halDisplayInit();
  halKeyboardInit();

  Con.println();
  Con.println("===============================================");
  Con.println(" Upsilon 1.1.2 pour ESP32-C3 (RISC-V) — FIRMWARE COMPLET");
  Con.println(" Poincare + Escher + 12 Apps + Python, HAL Ion ESP32");
  Con.println("===============================================");
  Con.printf("Chip : %s rev %d, %d MHz, flash %d octets\r\n",
             ESP.getChipModel(), ESP.getChipRevision(),
             ESP.getCpuFreqMHz(), ESP.getFlashChipSize());
  Con.printf("Heap libre : %d octets\r\n", ESP.getFreeHeap());
  Con.println("ECRAN REQUIS : ST7789 320x240 en SPI");
  Con.println("  MOSI=6 SCLK=7 CS=10 DC=20 RST=21 BL=5 (GRAM, zero RAM).");
  Con.println("Clavier : serie USB (0-9 . + - * / ^ ( ) ENTREE=EXE,");
  Con.println("  ESP=Back, fleches ANSI, ESPACE=OK, h=Home, a=Alpha,");
  Con.println("  s=Shift, x=XNT, v=Var, t=Toolbox, p=Pi, r=Sqrt,");
  Con.println("  BOOT maintenu = EXE.");
  Con.println("Diagnostic : 0x1D=verbose touches, 0x1E=self-test Poincare,");
  Con.println("  0x1C=self-test stockage, 0x1F=stats display,");
  Con.println("  0x1A=stream web ON, 0x18=OFF, 0x19=resync, 0x16=SD/HD.");
  Con.println("Reseau : 0x06 + ligne 'wifi scan|connect|status|off' ou 'bt scan'.");
  Con.println("Demarrage d'Upsilon...");
  Con.println();

  // 64 Ko de pile : RISC-V soft-float (doubles sur pile) consomme nettement
  // plus qu'ARM hard-float. 48 Ko provoquaient un stack overflow au chargement
  // des apps (menu principal). 32 Ko = la taille device d'origine debordait aussi.
  BaseType_t ok = xTaskCreate(
    ionTask, "ion", 16384 /* mots = 64 Ko */, nullptr, 1, nullptr);
  if (ok != pdPASS) {
    Con.println("ERREUR : tache ion non creee (pile) !");
  }
}

void loop() {
  // Tache Arduino : execution des commandes WiFi/BLE + LED de vie.
  halSysCmdPoll();
  static uint32_t last = 0;
  static bool on = false;
  if (millis() - last > 1000) {
    last = millis();
    on = !on;
    neopixelWrite(RGB_BUILTIN, 0, on ? 8 : 0, 0);
  }
  delay(20);
}
