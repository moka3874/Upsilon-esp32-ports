// HAL ESP32-C3 : commandes systeme (WiFi / Bluetooth) recues du PC.
// Le PC envoie 0x06 puis une ligne "wifi scan\n" : la ligne n'est PAS jouee
// comme des touches, elle est mise en file et executee par la tache Arduino
// (loop), pour ne pas bloquer l'UI Upsilon.
#pragma once
#include <stdint.h>

// Appele depuis feedByte (contexte ion) : accumule les octets de commande.
// Retourne true si l'octet a ete consomme (marqueur 0x06 ou ligne de commande).
bool halSysCmdFeed(uint8_t c);
// Appele depuis loop() (contexte Arduino) : execute la commande en attente.
void halSysCmdPoll();
