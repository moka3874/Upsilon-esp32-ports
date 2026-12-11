// HAL ESP32-S3 : auto-test du VRAI moteur Poincare.
// Utilise exactement l'API de l'app Calculation :
// ParseAndSimplifyAndApproximate + serialize (exact) + createLayout.
#include "hal_poinctest.h"
#include "hal_console.h"
#include <poincare/expression.h>
#include <poincare/preferences.h>
#include <poincare/print_float.h>
#include <apps/apps_container.h>
#include <string.h>

using namespace Poincare;

void halPoincareSelfTest() {
  Con.println("--- Poincare (moteur exact Upsilon) ---");
  Poincare::Context * ctx = nullptr;
  AppsContainer * container = AppsContainer::sharedAppsContainer();
  if (container) ctx = container->globalContext();

  struct T { const char * input; const char * exactAttendu; };
  static const T tests[] = {
    {"2*2", "4"},
    {"4/2", "2"},
    {"1/2+1/3", "5/6"},
    {"2^10", "1024"},
    {"123*456", "56088"},
    {"\xE2\x88\x9A(4)", "2"},          // √(4)
    {"\xE2\x88\x9A(2)^2", "2"},        // √(2)^2
    {"\xE2\x88\x9A(8)", "2\xC3\x97\xE2\x88\x9A(2)"},  // √(8) = 2×√(2) (× = U+00D7)
    {"cos(\xCF\x80/3)", "1/2"},        // cos(pi/3)
    {"sin(\xCF\x80/2)", "1"},          // sin(pi/2)
    {"(x+1)^2", "x^2+2\xC3\x97x+1"},
  };
  char exact[256];
  int ok = 0, total = 0;
  for (const T & t : tests) {
    total++;
    Expression simplified;
    Expression::ParseAndSimplifyAndApproximate(
      t.input, &simplified, nullptr, ctx,
      Preferences::ComplexFormat::Real,
      Preferences::AngleUnit::Radian,
      Preferences::UnitFormat::Metric);
    if (simplified.isUninitialized()) {
      Con.printf("FAIL %-12s : echec simplify\r\n", t.input);
      continue;
    }
    simplified.serialize(exact, sizeof(exact));
    Layout l = simplified.createLayout(
      Preferences::PrintFloatMode::Decimal,
      PrintFloat::k_numberOfStoredSignificantDigits);
    bool pass = strcmp(exact, t.exactAttendu) == 0 && !l.isUninitialized();
    if (pass) ok++;
    Con.printf("%s %-12s = %s\r\n", pass ? "OK  " : "FAIL", t.input, exact);
  }
  Con.printf("--- Poincare : %d/%d exacts OK ---\r\n", ok, total);
}
