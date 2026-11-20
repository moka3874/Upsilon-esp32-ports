// HAL ESP32-C3 : auto-test du stockage Ion.
#include "hal_storagetest.h"
#include "hal_console.h"
#include <ion/storage.h>
#include <string.h>

void halStorageSelfTest() {
  Con.println("--- Storage Ion (RAM 48 Ko) ---");
  Ion::Storage * s = Ion::Storage::sharedStorage();
  Con.printf("Taille dispo initiale : %d octets\r\n", (int)s->availableSize());

  const char * script = "print('hello esp32c3')\nfor i in range(3):\n  print(i*i)\n";
  auto st = s->createRecordWithExtension("test", "py", script, strlen(script) + 1);
  Con.printf("create test.py : %d (0=ok)\r\n", (int)st);
  Con.printf("Dispo apres create : %d octets\r\n", (int)s->availableSize());
  Con.printf("Nombre de records : %d\r\n", s->numberOfRecords());

  Ion::Storage::Record r = s->recordBaseNamedWithExtension("test", "py");
  if (r != Ion::Storage::Record()) {
    auto v = r.value();
    Con.printf("Lecture test.py (%d octets) : %.40s...\r\n", (int)v.size, (const char *)v.buffer);
  } else {
    Con.println("FAIL lecture test.py");
  }
  s->destroyRecord(r);
  Con.printf("Dispo apres destroy : %d octets\r\n", (int)s->availableSize());
  Con.printf("Nombre de records : %d\r\n", s->numberOfRecords());
  Con.println("--- Storage OK ---");
}
