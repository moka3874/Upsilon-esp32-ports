#include "tiktok_controller.h"
#include <ion/tiktok.h>
#include <ion/display.h>

namespace TikTok {

void Controller::ContentView::drawRect(KDContext * ctx, KDRect rect) const {
  ctx->fillRect(bounds(), KDColorBlack);
  ctx->drawString("TikTok", KDPoint(6, 6), KDFont::SmallFont, KDColorWhite,
                  KDColorBlack, bounds().width() - 12);
  ctx->drawString("En attente du flux PC...", KDPoint(6, 22),
                  KDFont::SmallFont, KDColor::RGB24(0xbfbfbf), KDColorBlack,
                  bounds().width() - 12);
  ctx->drawString("Haut/Bas = video suivante/precedente", KDPoint(6, 46),
                  KDFont::SmallFont, KDColor::RGB24(0x8c8c8c), KDColorBlack,
                  bounds().width() - 12);
  ctx->drawString("OK = j'aime  Retour arriere = pas interesse", KDPoint(6, 60),
                  KDFont::SmallFont, KDColor::RGB24(0x8c8c8c), KDColorBlack,
                  bounds().width() - 12);
  ctx->drawString("Echap = quitter", KDPoint(6, 74),
                  KDFont::SmallFont, KDColor::RGB24(0x8c8c8c), KDColorBlack,
                  bounds().width() - 12);
}

Controller::Controller(Responder * parentResponder) :
  ViewController(parentResponder)
{
}

void Controller::viewWillAppear() {
  ViewController::viewWillAppear();
  // Ouvrir l'app suffit : le PC demarre le flux et la 1ere video automatiquement
  // des qu'il recoit "[tk] start".
  Ion::TikTok::setActive(true);
}

void Controller::viewDidDisappear() {
  Ion::TikTok::setActive(false);
}

bool Controller::handleEvent(Ion::Events::Event event) {
  if (event == Ion::Events::Down) {
    Ion::TikTok::requestNext();
    return true;
  }
  if (event == Ion::Events::Up) {
    Ion::TikTok::requestPrevious();
    return true;
  }
  if (event == Ion::Events::OK || event == Ion::Events::EXE) {
    Ion::TikTok::toggleLike();
    return true;
  }
  if (event == Ion::Events::Backspace) {
    Ion::TikTok::requestDislike();
    return true;
  }
  return ViewController::handleEvent(event);
}

}
