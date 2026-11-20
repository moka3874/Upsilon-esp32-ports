// HAL ESP32-C3 : Ion::Timing.
#include <ion/timing.h>
#include <Arduino.h>

namespace Ion {
namespace Timing {

uint64_t millis() { return (uint64_t)::millis(); }

void msleep(uint32_t ms) { ::delay(ms); }

void usleep(uint32_t us) { ::delayMicroseconds(us); }

}
}
