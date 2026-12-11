// HAL ESP32-S3 : Ion::Console sur USB-Serial/JTAG.
#include "hal_console.h"
#include <ion/console.h>

ConClass Con;

namespace Ion {
namespace Console {

void writeChar(char c) { Con.write((uint8_t)c); }
char readChar() { return (char)Con.readBlocking(); }

void writeLine(const char * line, bool appendCRLF) {
  Con.print(line);
  if (appendCRLF) Con.println();
}

void readLine(char * line, int maxLineLength) {
  int i = 0;
  while (i + 1 < maxLineLength) {
    int r = Con.readBlocking();
    if (r < 0) continue;
    char c = (char)r;
    if (c == '\r') continue;
    if (c == '\n') break;
    line[i++] = c;
  }
  line[i] = 0;
}

bool transmissionDone() { return true; }

}
}
