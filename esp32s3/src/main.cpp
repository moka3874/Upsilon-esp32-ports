// Upsilon complet pour ESP32-S3 — point d'entree du portage.
// Initialise le HAL Ion (console USB-Serial/JTAG, display, clavier)
// puis lance le VRAI ion_main d'Upsilon (apps, Poincare, Python)
// dans une tache FreeRTOS dediee (64 Ko de pile).
// Difference C3 : Xtensa LX7 240 MHz, 512 Ko RAM, stockage Ion plein format.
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
  Con.println(" Upsilon 1.1.2 pour ESP32-S3 (Xtensa LX7) — FIRMWARE COMPLET");
  Con.println(" Poincare + Escher + 12 Apps + Python, HAL Ion ESP32");
  Con.println("===============================================");
  Con.printf("Chip : %s rev %d, %d MHz, flash %d octets\r\n",
             ESP.getChipModel(), ESP.getChipRevision(),
             ESP.getCpuFreqMHz(), ESP.getFlashChipSize());
  Con.printf("Heap libre : %d octets\r\n", ESP.getFreeHeap());
  Con.println("ECRAN REQUIS : ST7789 320x240 en SPI");
  Con.println("  MOSI=11 SCLK=12 CS=10 DC=9 RST=8 BL=21 (GRAM, zero RAM).");
  Con.println("  (GPIO19/20 reserves a l'USB natif, ne pas utiliser)");
  Con.println("Clavier matrice NumWorks 9x6 (layout B3, cf. NumWorks_pins_touches.csv) :");
  Con.println("  lignes  ROW_A..ROW_I = GPIO 1,2,4,5,6,7,41,42,47 (sorties, broches 1-9),");
  Con.println("  colonnes COL_1..COL_6 = GPIO 13,14,15,16,17,18 (pull-up, broches 10-15).");
  Con.println("  Ligne active a 0 ; touche pressee = colonne tiree a 0 ; debounce 2 scans.");
  Con.println("Clavier USB en parallele (0-9 . + - * / ^ ( ) ENTREE=EXE,");
  Con.println("  ESP=Back, fleches ANSI, ESPACE=OK, h=Home, a=Alpha,");
  Con.println("  s=Shift, x=XNT, v=Var, t=Toolbox, p=Pi, r=Sqrt,");
  Con.println("  BOOT maintenu = EXE.");
  Con.println("Diagnostic : 0x1D=verbose touches, 0x1E=self-test Poincare,");
  Con.println("  0x1C=self-test stockage, 0x1F=stats display,");
  Con.println("  0x1A=stream web ON, 0x18=OFF, 0x19=resync, 0x16=SD/HD.");
  Con.println("Reseau : 0x06 + ligne 'wifi scan|connect|status|off' ou 'bt scan'.");
  Con.println("Demarrage d'Upsilon...");
  Con.println();

  // 64 Ko de pile : les doubles restent en soft-float sur Xtensa ESP32-S3
  // (FPU simple precision uniquement), comme sur le C3. Meme taille que le
  // port C3, valeur stable (48 Ko debordaient au chargement du menu).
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
