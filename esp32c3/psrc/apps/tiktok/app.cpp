#include "app.h"
#include "apps/apps_container.h"
#include "apps/i18n.h"
#include "reader_icon.h"  // reutilise une icone existante (pas de nouvel asset)

namespace TikTok {

I18n::Message App::Descriptor::name() {
  return I18n::Message::TikTokApp;
}

I18n::Message App::Descriptor::upperName() {
  return I18n::Message::TikTokAppCapital;
}

const Image * App::Descriptor::icon() {
  return ImageStore::ReaderIcon;
}

App * App::Snapshot::unpack(Container * container) {
  return new (container->currentAppBuffer()) App(this);
}

App::Descriptor * App::Snapshot::descriptor() {
  static Descriptor descriptor;
  return &descriptor;
}

App::App(Snapshot * snapshot) :
  ::App(snapshot, &m_controller),
  m_controller(this)
{
}

}
