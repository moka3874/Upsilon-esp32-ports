#ifndef SETTINGS_NETWORK_CONTROLLER_H
#define SETTINGS_NETWORK_CONTROLLER_H

#include <escher.h>
#include <ion/wifi.h>

namespace Settings {

/* Ecran WiFi autonome (dessine directement, sans I18n) pour l'app Settings.
 * Scanne a la demande, liste les reseaux, connexion + saisie du mot de passe
 * au clavier. */
class NetworkController : public ViewController {
public:
  NetworkController(Responder * parentResponder);
  View * view() override { return &m_contentView; }
  const char * title() override { return "WiFi"; }
  void viewWillAppear() override;
  void viewDidDisappear() override;
  bool handleEvent(Ion::Events::Event event) override;

private:
  class ContentView : public View {
  public:
    ContentView(NetworkController * c) : m_c(c) {}
    void drawRect(KDContext * ctx, KDRect rect) const override;
    void markDirty() { markRectAsDirty(bounds()); }
    void markDirtyPwdLine() {
      KDRect b = bounds();
      markRectAsDirty(KDRect(0, b.height() - 32, b.width(), 32));
    }
  private:
    NetworkController * m_c;
  };

  int numberOfRows() const;
  void scan();
  void connectSelected();
  void appendPassword(const char * utf8);
  void drawPwdDirect();

  ContentView m_contentView;
  char m_ssids[Ion::Wifi::MaxNetworks * Ion::Wifi::MaxSSIDLength];
  int8_t m_rssi[Ion::Wifi::MaxNetworks];
  uint8_t m_secured[Ion::Wifi::MaxNetworks];
  int m_count;
  int m_selected;
  bool m_passwordMode;
  bool m_scanning;
  bool m_showPassword;
  char m_password[64];
  int m_passwordLen;
  char m_status[64];
};

}

#endif
