// HAL ESP32-S3 : auto-test du VRAI moteur Poincare d'Upsilon.
// Utilise exactement la meme API que l'app Calculation :
// Expression::ParseAndSimplifyAndApproximate + serialize.
// Declenche par l'octet 0x1E sur le port serie (contexte : tache ion).
#pragma once
void halPoincareSelfTest();
