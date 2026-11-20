#ifndef APPS_WIFI_STATUS_VIEW_H
#define APPS_WIFI_STATUS_VIEW_H

#include <escher.h>

/* Petite icone WiFi affichee dans la barre de titre, a gauche de la batterie,
 * uniquement lorsqu'une connexion WiFi est active. Rendu via un masque
 * anti-aliasé (aucun asset binaire externe). */
class WifiStatusView : public TransparentView {
public:
  constexpr static KDCoordinate k_width = 15;
  constexpr static KDCoordinate k_height = 10;
  KDSize minimalSizeForOptimalDisplay() const override;
  void drawRect(KDContext * ctx, KDRect rect) const override;
};

#endif
