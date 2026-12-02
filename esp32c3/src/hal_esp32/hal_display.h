// HAL ESP32-C3 : Ion::Display sur ST7789 320x240 (GRAM, zero RAM).
// Comme la vraie NumWorks : pas de framebuffer RAM, les pixels vont
// directement dans la GRAM de l'ecran via SPI (le C3 n'a que 320 Ko de RAM).
// pullRect renvoie du noir (MISO non cable, lecture GRAM impossible).
// Cablage (SuperMini) : MOSI=6 SCLK=7 CS=10 DC=20 RST=21 BL=5.
#pragma once
#include <stdint.h>

void halDisplayInit();
void halDisplayStats();
