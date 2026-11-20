#ifndef ION_TIKTOK_H
#define ION_TIKTOK_H

/* API de l'app TikTok (HAL ESP32-C3).
 *
 * Le PC fait tout le travail lourd : il telecharge la video TikTok (yt-dlp),
 * la decode et envoie les images RGB565 plein ecran par le port serie. La carte
 * ne fait qu'afficher les images et remonter les commandes (swipe / like).
 *
 * Cette API sert d'interface entre l'app Upsilon et le HAL. */

namespace Ion {
namespace TikTok {

/* Active/desactive la reception des images video. A l'activation, le HAL
 * previent le PC ("start") ; a la desactivation, "stop". Les images recues
 * quand ce n'est pas actif sont ignorees. */
void setActive(bool on);
bool active();

/* Commandes envoyees au PC (swipe vertical TikTok, like, pas interesse). */
void requestNext();
void requestPrevious();
void toggleLike();
void requestDislike();

}
}

#endif
