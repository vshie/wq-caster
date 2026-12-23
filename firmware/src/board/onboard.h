// IMU, clock and battery sense, all on the main board.
#pragma once
#include <Wire.h>

#include "core.h"

namespace onboard {

class Imu {
 public:
  bool begin(TwoWire& bus);
  bool read(core::Motion& out);
  uint8_t address() const { return addr_; }

 private:
  TwoWire* bus_ = nullptr;
  uint8_t addr_ = 0;
};

class Clock {
 public:
  bool begin(TwoWire& bus);
  bool read(core::RtcTime& out);
  bool set(int year, int month, int day, int hour, int minute, int second);

 private:
  TwoWire* bus_ = nullptr;
};

float readVcc();

}  // namespace onboard
