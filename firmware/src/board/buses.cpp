#include "buses.h"

#include "../pins.h"

namespace buses {
namespace {

bool g_shared = false;

std::vector<uint8_t> scan(TwoWire& bus) {
  std::vector<uint8_t> found;
  for (uint8_t a = 0x08; a < 0x78; ++a) {
    bus.beginTransmission(a);
    if (bus.endTransmission() == 0) found.push_back(a);
  }
  return found;
}

bool hasProbe(const std::vector<uint8_t>& addrs) {
  for (uint8_t a : addrs)
    if (a == 0x40 || a == 0x48 || a == 0x76 || a == 0x77) return true;
  return false;
}

}  // namespace

Scan begin() {
  Scan s;
  Wire.begin(PIN_PROBE_SDA, PIN_PROBE_SCL, 100000);
  Wire1.begin(PIN_ONBOARD_SDA, PIN_ONBOARD_SCL, 400000);
  Wire.setTimeOut(20);
  Wire1.setTimeOut(20);
  s.probe = scan(Wire);
  s.onboard = scan(Wire1);
  if (!hasProbe(s.probe) && hasProbe(s.onboard)) {
    s.shared = true;
    Wire.end();
    Wire1.end();
    Wire.begin(PIN_ONBOARD_SDA, PIN_ONBOARD_SCL, 100000);
    Wire.setTimeOut(20);
  }
  g_shared = s.shared;
  return s;
}

TwoWire& onboard() { return g_shared ? Wire : Wire1; }

}  // namespace buses
