#ifndef TIKTOK_CONTROLLER_H
#define TIKTOK_CONTROLLER_H

#include <escher.h>

namespace TikTok {

/* Ecran TikTok : plein cadre sous la barre de titre. Les images video sont
 * poussees directement a l'ecran par le HAL (hors Escher) ; ce controleur ne
 * dessine qu'un fond d'attente et remonte les commandes clavier au PC. */
class Controller : public ViewController {
public:
  Controller(Responder * parentResponder);
  View * view() override { return &m_view; }
  void viewWillAppear() override;
  void viewDidDisappear() override;
  bool handleEvent(Ion::Events::Event event) override;
private:
  class ContentView : public View {
  public:
    void drawRect(KDContext * ctx, KDRect rect) const override;
  };
  ContentView m_view;
};

}

#endif
