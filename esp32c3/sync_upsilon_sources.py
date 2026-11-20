#!/usr/bin/env python3
"""Synchronise les VRAIES sources Upsilon vers le projet ESP32-C3 (PlatformIO lib).

Strategie : on MIROITE la liste des .o du build device-bootloader precedent.
Chaque .o correspond a un .cpp/.c compile pour epsilon.onboarding -> meme
ensemble de fichiers, memes variantes (onboarding, icones inlinees, i18n...).
Les fichiers generes (i18n, palette, fonts, icones, genhdr) sont repris depuis
output/ tels quels. Seul le HAL Ion device (ARM/STM32) est remplace par le
HAL ESP32-C3 (lib/IonESP32).
"""
import pathlib
import shutil
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent  # racine repo Upsilon
BUILD = ROOT / "output" / "release" / "device" / "bootloader"
LIB = pathlib.Path(__file__).resolve().parent / "lib" / "Upsilon"
SRC = LIB / "src"
GEN = SRC / "gen"  # sous src/ : PlatformIO ne compile que src/
PSRC = pathlib.Path(__file__).resolve().parent / "psrc"  # fichiers ajoutes par le port

SKIP_SUBSTR = (
    "ion/src/device",
    "/bench",
    "/flasher",
    "dfu.",
    "dfu_",
    "/quiz",
    "escher/image/inliner",
    "kandinsky/fonts/rasterizer",
    "bootloader/",
    # Stockage Ion device (section linker custom STM32) -> remplace par HAL ESP32
    "ion/src/shared/storage.cpp",
    "ion/src/shared/internal_storage.cpp",
)

# Headers : on copie tous les .h/.hpp/.inc des arbres utiles
HEADER_TREES = [
    "poincare/include",
    "poincare/src",
    "kandinsky/include",
    "kandinsky/src",
    "escher/include",
    "escher/src",
    "apps",
    "python/src",
    "python/port",
    "ion/include",
    "ion/src/shared",
    "ion/src/external",
    "liba/include",
    "liba/src",
    "libaxx/include",
]
HEADER_EXTS = {".h", ".hpp", ".inc"}

SKIP_HEADER_SUBSTR = (
    "ion/src/device",
    "ion/src/simulator",
)


def main():
    if not BUILD.is_dir():
        sys.exit(f"Build de reference introuvable : {BUILD}")
    objs = sorted(BUILD.rglob("*.o"))
    print(f"{len(objs)} objets dans le build de reference")
    copied_src = 0
    skipped = 0
    for o in objs:
        rel = o.relative_to(BUILD).as_posix()  # ex: poincare/src/addition.o
        if any(s in rel for s in SKIP_SUBSTR):
            skipped += 1
            continue
        base = rel[: -len(".o")]
        # retrouver la source : .cpp/.c/.s dans le repo ou genere dans output
        src = None
        for ext in (".cpp", ".c", ".s", ".S"):
            cand = ROOT / (base + ext)
            if cand.is_file():
                src = cand
                break
        generated = False
        if src is None:
            for ext in (".cpp", ".c"):
                cand = BUILD / (base + ext)
                if cand.is_file():
                    src = cand
                    generated = True
                    break
        if src is None:
            print(f"  ! source introuvable pour {rel}")
            continue
        dst = (GEN if generated else SRC) / (base + src.suffix)
        dst.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(src, dst)
        # copier le .h genere jumeau si present dans output
        if generated:
            h = src.parent / (src.stem + ".h")
            if h.is_file():
                dh = dst.parent / h.name
                shutil.copy2(h, dh)
        copied_src += 1

    copied_h = 0
    for tree in HEADER_TREES:
        t = ROOT / tree
        if not t.is_dir():
            print(f"  ! arbre absent : {tree}")
            continue
        for f in t.rglob("*"):
            if not f.is_file() or f.suffix not in HEADER_EXTS:
                continue
            rel = f.relative_to(ROOT).as_posix()
            if any(s in rel for s in SKIP_HEADER_SUBSTR):
                continue
            # ne pas ecraser un .cpp genere deja place ? les .h n'entrent pas en conflit
            dst = SRC / rel
            if dst.is_file():
                continue
            dst.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(f, dst)
            copied_h += 1

    # genhdr python (qstr)
    for h in (BUILD / "python" / "port" / "genhdr").glob("*.h"):
        d = GEN / "python" / "port" / "genhdr" / h.name
        d.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(h, d)

    # i18n + palette explicites (au cas ou le miroir les aurait manques)
    for rel in ("apps/i18n.h", "apps/i18n.cpp", "escher/palette.h"):
        s = BUILD / rel
        if s.is_file():
            d = GEN / rel
            d.parent.mkdir(parents=True, exist_ok=True)
            if not d.is_file():
                shutil.copy2(s, d)

    # Fichiers hors miroir (pas de .o dans le build device, mais requis)
    extras = [
        ("liba/src/bridge.c", "liba/src/bridge.c"),
        ("liba/src/strlcat.c", "liba/src/strlcat.c"),
        ("liba/src/strlcpy.c", "liba/src/strlcpy.c"),
        ("poincare/test/tree/blob_node.h", "poincare/test/tree/blob_node.h"),
        ("poincare/test/tree/pair_node.h", "poincare/test/tree/pair_node.h"),
        ("kandinsky/fonts/code_points.h", "kandinsky/fonts/code_points.h"),
    ]
    for src_rel, _ in extras:
        s = ROOT / src_rel
        d = SRC / src_rel
        if s.is_file() and not d.is_file():
            d.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(s, d)

    # Fichiers propres au port (ecran WiFi Settings, API Ion WiFi, ...) :
    # copies par-dessus l'arbre synchronise.
    copied_psrc = 0
    if PSRC.is_dir():
        for f in PSRC.rglob("*"):
            if not f.is_file():
                continue
            rel = f.relative_to(PSRC)
            d = SRC / rel
            d.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(f, d)
            copied_psrc += 1
    print(f"fichiers port (psrc) copies : {copied_psrc}")

    apply_esp32_patches()

    print(f"sources copiees : {copied_src}, headers : {copied_h}, ignores : {skipped}")
    print(f"lib Upsilon : {LIB} ({sum(1 for _ in LIB.rglob('*'))} entrees)")


# --- Patchs ESP32-C3 (reappliques a chaque synchro) ---
# 1. RISC-V ILP32 newlib : int32_t == long != int -> surcharges Integer(int)
#    (sans quoi Integer(32) est ambigu).
# 2. newlib definit TOUJOURS _BIG_ENDIAN (constante 4321) meme en little-endian
#    -> les "#ifdef _BIG_ENDIAN" d'Upsilon prenaient la branche big-endian a
#    tort (swap des quotients, union ieee754, couleurs d'icones). Test GCC robuste.
# 3. Section linker ".static_storage" specifique STM32 -> .bss normal.
# 4. Tas apps externes NWA (binaires ARM, inexecutables sur RISC-V) reduit :
#    119450 -> 16384 octets (RAM statique limitee a 320 Ko).
# 5. Icone WiFi dans la barre de titre (a gauche de la batterie), affichee quand
#    Ion::Wifi::isConnected(). Implementee comme SOUS-VUE (WifiStatusView, ajoutee
#    dans psrc/) dessinee en dernier, sinon la vue du titre (fond pleine largeur)
#    recouvrirait l'icone dessinee par TitleBarView::drawRect.
_TB_SAL_OLD = (
    "  KDSize shiftAlphaLockSize = m_shiftAlphaLockView.minimalSizeForOptimalDisplay();\n"
    "  if (GlobalPreferences::sharedGlobalPreferences()->isInExamMode()) {\n"
    "   // The Shift/Alpha frame is shifted when examination mode is active\n"
    "    m_shiftAlphaLockView.setFrame(KDRect(bounds().width()-clockSize.width()-batterySize.width()-k_examIconWidth-Metric::TitleBarExternHorizontalMargin-2*k_alphaRightMargin-shiftAlphaLockSize.width(), (bounds().height()- shiftAlphaLockSize.height())/2, shiftAlphaLockSize), force);\n"
    "  } else {\n"
    "    m_shiftAlphaLockView.setFrame(KDRect(bounds().width()-clockSize.width()-batterySize.width()-Metric::TitleBarExternHorizontalMargin-k_alphaRightMargin-shiftAlphaLockSize.width(), (bounds().height()- shiftAlphaLockSize.height())/2, shiftAlphaLockSize), force);\n"
    "  }\n"
    "}"
)
_TB_SAL_NEW = (
    "  KDSize shiftAlphaLockSize = m_shiftAlphaLockView.minimalSizeForOptimalDisplay();\n"
    "  KDCoordinate shiftAlphaX;\n"
    "  if (GlobalPreferences::sharedGlobalPreferences()->isInExamMode()) {\n"
    "   // The Shift/Alpha frame is shifted when examination mode is active\n"
    "    shiftAlphaX = bounds().width()-clockSize.width()-batterySize.width()-k_examIconWidth-Metric::TitleBarExternHorizontalMargin-2*k_alphaRightMargin-shiftAlphaLockSize.width();\n"
    "  } else {\n"
    "    shiftAlphaX = bounds().width()-clockSize.width()-batterySize.width()-Metric::TitleBarExternHorizontalMargin-k_alphaRightMargin-shiftAlphaLockSize.width();\n"
    "  }\n"
    "  m_shiftAlphaLockView.setFrame(KDRect(shiftAlphaX, (bounds().height()- shiftAlphaLockSize.height())/2, shiftAlphaLockSize), force);\n"
    "  /* Icone WiFi, a gauche du bloc shift/alpha donc a gauche de la batterie. */\n"
    "  KDSize wifiSize = m_wifiStatusView.minimalSizeForOptimalDisplay();\n"
    "  m_wifiStatusView.setFrame(KDRect(shiftAlphaX - k_wifiRightMargin - wifiSize.width(), (bounds().height()- wifiSize.height())/2, wifiSize), force);\n"
    "}"
)
PATCHES = [
    ("poincare/include/poincare/integer.h",
     "  Integer(native_int_t i = 0);\n  Integer(double_native_int_t i);",
     "  Integer(native_int_t i = 0);\n  Integer(double_native_int_t i);\n"
     "#if defined(__riscv)\n"
     "  /* ESP32-C3 (RV32 ILP32, newlib) : int32_t == long, distinct de int.\n"
     "   * Sans ces surcharges, Integer(32) est ambigu (int->long vs int->long long).\n"
     "   * Sur ARM int32_t == int donc le probleme ne se pose pas. */\n"
     "  Integer(int i) : Integer((double_native_int_t)i) {}\n"
     "  Integer(unsigned int i) : Integer((double_native_int_t)i) {}\n"
     "#endif"),
    ("poincare/src/integer.cpp",
     "  // Swap each pair of digits in qDigits if on a big-endian architecture\n  #ifdef _BIG_ENDIAN",
     "  // Swap each pair of digits in qDigits if on a big-endian architecture\n"
     "  // NOTE ESP32 : test robuste via macros GCC. L'ancien \"#ifdef _BIG_ENDIAN\"\n"
     "  // est vrai sur newlib (constante 4321 toujours definie) meme en little-endian !\n"
     "  #if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__"),
    ("poincare/include/poincare/ieee754.h",
     "private:\n  #ifdef _BIG_ENDIAN",
     "private:\n  // NOTE ESP32 : \"#ifdef _BIG_ENDIAN\" est vrai sur newlib meme en little-endian.\n"
     "  #if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__"),
    ("escher/src/image_view.cpp",
     "  // If we are on a big-endian CPU, we need to swap the bytes\n  #if _BIG_ENDIAN",
     "  // If we are on a big-endian CPU, we need to swap the bytes\n"
     "  // NOTE ESP32 : \"#if _BIG_ENDIAN\" est vrai sur newlib meme en little-endian.\n"
     "  #if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__"),
    ("escher/src/icon_view.cpp",
     "  // If we are on a big-endian CPU, we need to swap the bytes\n  #if _BIG_ENDIAN",
     "  // If we are on a big-endian CPU, we need to swap the bytes\n"
     "  // NOTE ESP32 : \"#if _BIG_ENDIAN\" est vrai sur newlib meme en little-endian.\n"
     "  #if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__"),
    ("ion/src/shared/storage.cpp",
     '#ifdef __APPLE__\nuint32_t __attribute__((section("__DATA,.static_storage"))) staticStorageArea[sizeof(Storage)/sizeof(uint32_t)] = {0};\n#else\nuint32_t __attribute__((section(".static_storage"))) staticStorageArea[sizeof(Storage)/sizeof(uint32_t)] = {0};\n#endif',
     '// ESP32-C3 : pas de section linker ".static_storage" (specifique STM32).\n// Le Storage vit en .bss normal (48 Ko de records + objet).\nuint32_t staticStorageArea[sizeof(Storage)/sizeof(uint32_t)] = {0};'),
    ("apps/home/app.h",
     "  static constexpr int k_externalHeapSize = 119450;",
     "  /* ESP32-C3 : reduit de 119450 (les apps externes NWA sont des binaires ARM,\n"
     "   * inexecutables sur RISC-V ; ce tas ne sert qu'a les etager). 4 Ko\n"
     "   * suffisent pour l'API archive. Gain de RAM statique. */\n"
     "  static constexpr int k_externalHeapSize = 4096;"),
    ("ion/include/ion/internal_storage.h",
     "#else\n  constexpr static size_t k_storageSize = 49152;\n#endif",
     "#else\n"
     "  /* ESP32-C3 : reduit (49152 -> 32768) pour cohabiter avec la pile WiFi.\n"
     "   * Le stockage est de toute facon volatile (RAM) sur cette cible. */\n"
     "  constexpr static size_t k_storageSize = 32768;\n#endif"),
    # --- Ecran WiFi dans Settings (ajout en premier) ---
    ("apps/settings/main_controller_prompt_none.cpp",
     "constexpr SettingsMessageTree s_modelMenu[] =\n  {SettingsMessageTree(I18n::Message::MathOptions, s_modelMathOptionsChildren),",
     "constexpr SettingsMessageTree s_modelMenu[] =\n"
     "  {SettingsMessageTree(I18n::Message::Default),  // WiFi (texte brut gere dans MainController)\n"
     "     SettingsMessageTree(I18n::Message::MathOptions, s_modelMathOptionsChildren),"),
    ("apps/settings/main_controller.h",
     '#include "sub_menu/brightness_controller.h"',
     '#include "sub_menu/brightness_controller.h"\n#include "sub_menu/network_controller.h"'),
    ("apps/settings/main_controller.h",
     "  constexpr static int k_indexOfMathOptionsChildren = 0;",
     "  constexpr static int k_indexOfMathOptionsChildren = 1;  // +1 : WiFi en tete"),
    ("apps/settings/main_controller.h",
     "  constexpr static int k_numberOfSimpleChevronCells = 10;",
     "  constexpr static int k_numberOfSimpleChevronCells = 12;"),
    ("apps/settings/main_controller.h",
     "  ExternalController m_externalController;",
     "  ExternalController m_externalController;\n  NetworkController m_networkController;"),
    ("apps/settings/main_controller.cpp",
     "  m_externalController(this)\n{",
     "  m_externalController(this),\n  m_networkController(this)\n{"),
    ("apps/settings/main_controller.cpp",
     "bool MainController::handleEvent(Ion::Events::Event event) {\n"
     "  GlobalPreferences * globalPreferences = GlobalPreferences::sharedGlobalPreferences();",
     "bool MainController::handleEvent(Ion::Events::Event event) {\n"
     "  if (selectedRow() == 0) {  // entree WiFi\n"
     "    if (event == Ion::Events::OK || event == Ion::Events::EXE || event == Ion::Events::Right) {\n"
     "      stackController()->push(&m_networkController);\n"
     "      return true;\n"
     "    }\n"
     "    return false;\n"
     "  }\n"
     "  GlobalPreferences * globalPreferences = GlobalPreferences::sharedGlobalPreferences();"),
    ("apps/settings/main_controller.cpp",
     "void MainController::willDisplayCellForIndex(HighlightCell * cell, int index) {\n"
     "  GlobalPreferences * globalPreferences = GlobalPreferences::sharedGlobalPreferences();",
     "void MainController::willDisplayCellForIndex(HighlightCell * cell, int index) {\n"
     "  if (index == 0) {  // entree WiFi : texte brut (pas de message i18n)\n"
     "    MessageTableCellWithChevronAndMessage * c = (MessageTableCellWithChevronAndMessage *)cell;\n"
      "    static_cast<MessageTextView *>(c->labelView())->setText(\"WiFi\");\n"
      "    return;\n"
      "  }\n"
      "  GlobalPreferences * globalPreferences = GlobalPreferences::sharedGlobalPreferences();"),
    # --- Icone WiFi dans la barre de titre (sous-vue WifiStatusView) ---
    ("apps/title_bar_view.h",
     '#include "shift_alpha_lock_view.h"\n#include <apps/i18n.h>',
     '#include "shift_alpha_lock_view.h"\n#include "wifi_status_view.h"\n#include <apps/i18n.h>'),
    ("apps/title_bar_view.h",
     "  constexpr static KDCoordinate k_alphaRightMargin = 5;",
     "  constexpr static KDCoordinate k_alphaRightMargin = 5;\n  constexpr static KDCoordinate k_wifiRightMargin = 4;"),
    ("apps/title_bar_view.h",
     "  BufferTextView m_clockView;\n  int m_hours;",
     "  BufferTextView m_clockView;\n  WifiStatusView m_wifiStatusView;\n  int m_hours;"),
    ("apps/title_bar_view.cpp",
     "int TitleBarView::numberOfSubviews() const {\n  return 6;\n}",
     "int TitleBarView::numberOfSubviews() const {\n  return 7;\n}"),
    ("apps/title_bar_view.cpp",
     "  if (index == 4) {\n    return &m_clockView;\n  }\n  return &m_batteryView;\n}",
     "  if (index == 4) {\n    return &m_clockView;\n  }\n  if (index == 5) {\n    return &m_batteryView;\n  }\n  return &m_wifiStatusView;\n}"),
    ("apps/title_bar_view.cpp", _TB_SAL_OLD, _TB_SAL_NEW),
    # --- Messages I18n de l'app TikTok (i18n genere) ---
    ("apps/i18n.h",
     "  Zeros,\n  Zinc,\n};",
     "  Zeros,\n  Zinc,\n  TikTokApp,\n  TikTokAppCapital,\n};"),
    ("apps/i18n.cpp",
     "constexpr static const char * messages[1378][8] = {",
     "constexpr static const char * messages[1380][8] = {"),
    ("apps/i18n.cpp",
     'constexpr static char huZinc[] = "Cink";',
     'constexpr static char huZinc[] = "Cink";\n'
     'constexpr static char enTikTokApp[] = "TikTok";\n'
     'constexpr static char frTikTokApp[] = "TikTok";\n'
     'constexpr static char nlTikTokApp[] = "TikTok";\n'
     'constexpr static char ptTikTokApp[] = "TikTok";\n'
     'constexpr static char itTikTokApp[] = "TikTok";\n'
     'constexpr static char deTikTokApp[] = "TikTok";\n'
     'constexpr static char esTikTokApp[] = "TikTok";\n'
     'constexpr static char huTikTokApp[] = "TikTok";\n'
     'constexpr static char enTikTokAppCapital[] = "TIKTOK";\n'
     'constexpr static char frTikTokAppCapital[] = "TIKTOK";\n'
     'constexpr static char nlTikTokAppCapital[] = "TIKTOK";\n'
     'constexpr static char ptTikTokAppCapital[] = "TIKTOK";\n'
     'constexpr static char itTikTokAppCapital[] = "TIKTOK";\n'
     'constexpr static char deTikTokAppCapital[] = "TIKTOK";\n'
     'constexpr static char esTikTokAppCapital[] = "TIKTOK";\n'
     'constexpr static char huTikTokAppCapital[] = "TIKTOK";'),
    ("apps/i18n.cpp",
     "  {enZinc, frZinc, nlZinc, ptZinc, itZinc, deZinc, esZinc, huZinc, },\n};",
     "  {enZinc, frZinc, nlZinc, ptZinc, itZinc, deZinc, esZinc, huZinc, },\n"
     "  {enTikTokApp, frTikTokApp, nlTikTokApp, ptTikTokApp, itTikTokApp, deTikTokApp, esTikTokApp, huTikTokApp, },\n"
     "  {enTikTokAppCapital, frTikTokAppCapital, nlTikTokAppCapital, ptTikTokAppCapital, itTikTokAppCapital, deTikTokAppCapital, esTikTokAppCapital, huTikTokAppCapital, },\n};"),
]


def apply_esp32_patches():
    applied = 0
    for rel, old, new in PATCHES:
        p = SRC / rel
        if not p.is_file():
            print(f"  ! patch cible absente : {rel}")
            continue
        text = p.read_text(encoding="utf-8")
        if new in text:
            continue  # deja applique
        if old not in text:
            print(f"  ! patch sans effet (contexte change) : {rel}")
            continue
        p.write_text(text.replace(old, new, 1), encoding="utf-8")
        applied += 1
    print(f"patchs ESP32 appliques : {applied}/{len(PATCHES)}")


if __name__ == "__main__":
    main()
