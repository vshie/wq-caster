#include "carrier_clock.h"

#include <Arduino.h>
#include <Wire.h>

#include "buses.h"

namespace carrier {
namespace {

constexpr uint8_t kAddr = 0x6F;

class Bus : public core::ClockBus {
 public:
  bool read(uint8_t reg, uint8_t* data, int n) override {
    buses::Lock lock;
    Wire.beginTransmission(kAddr);
    Wire.write(reg);
    if (Wire.endTransmission(false) != 0) return false;
    if (Wire.requestFrom(kAddr, static_cast<size_t>(n)) != static_cast<size_t>(n)) return false;
    for (int i = 0; i < n; ++i) data[i] = Wire.read();
    return true;
  }
  bool write(uint8_t reg, const uint8_t* data, int n) override {
    buses::Lock lock;
    Wire.beginTransmission(kAddr);
    Wire.write(reg);
    Wire.write(data, n);
    return Wire.endTransmission() == 0;
  }
  int64_t bootMs() override { return esp_timer_get_time() / 1000; }
  void sleepMs(int ms) override { delay(ms); }
};

}  // namespace

core::BackupClock& clock() {
  static Bus bus;
  static core::BackupClock instance(bus);
  return instance;
}

}  // namespace carrier
