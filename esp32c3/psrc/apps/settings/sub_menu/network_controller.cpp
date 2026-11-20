#include "network_controller.h"
#include <kandinsky/ion_context.h>
#include <ion/display.h>
#include <string.h>
#include <stdio.h>

namespace Settings {

NetworkController::NetworkController(Responder * parentResponder) :
  ViewController(parentResponder),
  m_contentView(this),
  m_count(0),
  m_selected(0),
  m_passwordMode(false),
  m_scanning(false),
  m_showPassword(false),
  m_passwordLen(0)
{
  m_status[0] = 0;
  m_password[0] = 0;
}

void NetworkController::viewWillAppear() {
  ViewController::viewWillAppear();
  m_count = 0;
  m_selected = 0;
  m_passwordMode = false;
  m_showPassword = false;
  snprintf(m_status, sizeof(m_status), "OK = scanner les reseaux WiFi");
  Ion::Wifi::refreshScreen();
}

void NetworkController::viewDidDisappear() {
  Ion::Wifi::setTextEntry(false);
  /* On NE coupe PAS le WiFi : la connexion et l'icone de la barre de titre
   * doivent rester actives en revenant a l'accueil ou dans une autre appli. */
}

int NetworkController::numberOfRows() const {
  return m_count == 0 ? 1 : m_count + 1;  // +1 : ligne "Rescanner"
}

void NetworkController::scan() {
  Ion::Wifi::setTextEntry(false);
  m_passwordMode = false;
  m_passwordLen = 0;
  m_password[0] = 0;
  snprintf(m_status, sizeof(m_status), "Scan en cours...");
  Ion::Wifi::refreshScreen();
  m_count = Ion::Wifi::scan(m_ssids, m_rssi, m_secured, Ion::Wifi::MaxNetworks);
  m_selected = 0;
  snprintf(m_status, sizeof(m_status), "%d reseau(x). OK=connecter", m_count);
  Ion::Wifi::refreshScreen();
}

void NetworkController::connectSelected() {
  Ion::Wifi::setTextEntry(false);
  if (m_selected < 0 || m_selected >= m_count) {
    return;
  }
  const char * ssid = m_ssids + m_selected * Ion::Wifi::MaxSSIDLength;
  snprintf(m_status, sizeof(m_status), "Connexion a %s...", ssid);
  Ion::Wifi::refreshScreen();
  bool ok = Ion::Wifi::connect(ssid, m_password);
  if (ok) {
    snprintf(m_status, sizeof(m_status), "Connecte: %s", Ion::Wifi::ipAddress());
  } else {
    snprintf(m_status, sizeof(m_status), "Echec connexion a %s", ssid);
  }
  Ion::Wifi::refreshScreen();
}

void NetworkController::appendPassword(const char * utf8) {
  if (!utf8) {
    return;
  }
  size_t n = strlen(utf8);
  while (n > 0 && m_passwordLen < (int)sizeof(m_password) - 1) {
    m_password[m_passwordLen++] = *utf8++;
    n--;
  }
  m_password[m_passwordLen] = 0;
}

// Dessine la ligne mot de passe directement a l'ecran (coordonnees absolues),
// sans passer par le mecanisme de redraw d'Escher (peu fiable sur cet ecran).
void NetworkController::drawPwdDirect() {
  char shown[28];
  int n = m_passwordLen;
  if (n > 26) n = 26;
  if (m_showPassword) {
    memcpy(shown, m_password, n);
  } else {
    for (int i = 0; i < n; i++) shown[i] = '*';
  }
  shown[n] = 0;
  char full[40];
  snprintf(full, sizeof(full), "Mdp: %s", shown);
  int y = Ion::Display::Height - 16;
  KDIonContext * ctx = KDIonContext::sharedContext();
  ctx->setOrigin(KDPointZero);
  ctx->setClippingRect(KDRect(0, y, Ion::Display::Width, 16));
  ctx->fillRect(KDRect(0, y, Ion::Display::Width, 16), KDColorBlack);
  ctx->drawString(full, KDPoint(2, y + 2), KDFont::SmallFont, KDColorWhite,
                  KDColorBlack, Ion::Display::Width - 4);
}

bool NetworkController::handleEvent(Ion::Events::Event event) {
  if (m_passwordMode) {
    if (event == Ion::Events::EXE || event == Ion::Events::OK) {
      m_passwordMode = false;
      Ion::Wifi::setTextEntry(false);
      connectSelected();
      return true;
    }
    if (event == Ion::Events::Backspace) {
      if (m_passwordLen > 0) {
        m_password[--m_passwordLen] = 0;
      }
      drawPwdDirect();
      return true;
    }
    if (event == Ion::Events::Back) {
      m_passwordMode = false;
      Ion::Wifi::setTextEntry(false);
      snprintf(m_status, sizeof(m_status), "Annule");
      Ion::Wifi::refreshScreen();
      return true;
    }
    if (event == Ion::Events::Var) {  // 'v' : afficher/masquer le mot de passe
      m_showPassword = !m_showPassword;
      drawPwdDirect();
      return true;
    }
    const char * t = event.text();
    if (t) {
      appendPassword(t);
      drawPwdDirect();  // MAJ immediate de la ligne mot de passe
      return true;
    }
    return true;
  }

  if (event == Ion::Events::Up) {
    if (m_selected > 0) m_selected--;
    Ion::Wifi::refreshScreen();
    return true;
  }
  if (event == Ion::Events::Down) {
    if (m_selected < numberOfRows() - 1) m_selected++;
    Ion::Wifi::refreshScreen();
    return true;
  }
  if (event == Ion::Events::OK || event == Ion::Events::EXE) {
    if (m_count == 0 || m_selected >= m_count) {
      scan();
      return true;
    }
    if (m_secured[m_selected]) {
      m_passwordMode = true;
      m_showPassword = false;
      m_passwordLen = 0;
      m_password[0] = 0;
      Ion::Wifi::setTextEntry(true);
      snprintf(m_status, sizeof(m_status), "Mot de passe :");
      Ion::Wifi::refreshScreen();
    } else {
      connectSelected();
    }
    return true;
  }
  if (event == Ion::Events::Back) {
    return false;
  }
  return false;
}

void NetworkController::ContentView::drawRect(KDContext * ctx, KDRect rect) const {
  const KDColor bg = KDColorWhite;
  const KDColor fg = KDColorBlack;
  KDRect b = bounds();
  ctx->fillRect(b, bg);

  const NetworkController * c = m_c;
  int y = 1;
  ctx->drawString(c->m_status, KDPoint(2, y), KDFont::SmallFont, fg, bg, b.width() - 4);
  y += 14;

  if (!c->m_passwordMode) {
    int rows = c->numberOfRows();
    for (int i = 0; i < rows && y < b.height() - 12; i++) {
      char line[64];
      if (c->m_count == 0) {
        snprintf(line, sizeof(line), "Scanner les reseaux WiFi");
      } else if (i >= c->m_count) {
        snprintf(line, sizeof(line), "Rescanner");
      } else {
        const char * lock = c->m_secured[i] ? "[*]" : "[ ]";
        snprintf(line, sizeof(line), "%s %4ddBm %s", lock, (int)c->m_rssi[i],
                 c->m_ssids + i * Ion::Wifi::MaxSSIDLength);
      }
      bool sel = (i == c->m_selected);
      KDColor rowBg = sel ? KDColor::RGB24(0x2E8B57) : bg;
      KDColor rowFg = sel ? KDColorWhite : fg;
      ctx->fillRect(KDRect(0, y - 1, b.width(), 14), rowBg);
      ctx->drawString(line, KDPoint(2, y), KDFont::SmallFont, rowFg, rowBg, b.width() - 4);
      y += 14;
    }
  } else {
    // Aide + ligne mot de passe en bas
    int hintY = b.height() - 28;
    ctx->drawString("tapez le mdp - EXE=valider - v=voir - Back=annuler",
                    KDPoint(2, hintY), KDFont::SmallFont, fg, bg, b.width() - 4);
    char pl[90];
    char shown[28];
    if (c->m_showPassword) {
      int n = c->m_passwordLen;
      if (n > 26) n = 26;
      memcpy(shown, c->m_password, n);
      shown[n] = 0;
    } else {
      int n = c->m_passwordLen;
      if (n > 26) n = 26;
      for (int i = 0; i < n; i++) shown[i] = '*';
      shown[n] = 0;
    }
    snprintf(pl, sizeof(pl), "Mdp: %s", shown);
    ctx->fillRect(KDRect(0, b.height() - 15, b.width(), 15), KDColorBlack);
    ctx->drawString(pl, KDPoint(2, b.height() - 14), KDFont::SmallFont, KDColorWhite,
                    KDColorBlack, b.width() - 4);
  }
}

}
