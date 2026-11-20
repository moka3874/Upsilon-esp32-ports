#ifndef ION_WIFI_H
#define ION_WIFI_H

#include <stdint.h>

namespace Ion {
namespace Wifi {

constexpr int MaxSSIDLength = 33;
constexpr int MaxNetworks = 18;

/* Remplit ssids (maxNetworks * MaxSSIDLength, une entree par reseau),
 * rssi et secured (0/1). Retourne le nombre de reseaux trouves.
 * Bloquant (~2-3 s). */
int scan(char * ssids, int8_t * rssi, uint8_t * secured, int maxNetworks);

/* Connexion bloquante (timeout interne). Retourne true si connecte. */
bool connect(const char * ssid, const char * password);

bool isConnected();
const char * ipAddress();  // "" si non connecte
void disconnect();

/* Active la saisie de texte : le port serie/clavier transmet alors les
 * caracteres (lettres incluses) au lieu des raccourcis clavier. */
void setTextEntry(bool on);
bool textEntryActive();

/* Force un redraw complet de l'ecran (fiable sur cet ecran custom). */
void refreshScreen();

}
}

#endif
