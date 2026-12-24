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
  // Sets the clock and holds it there until release(). It then first ticks over
  // 0.508 s later, which allows setting it to a fraction of a second.
  bool setHeld(int64_t epoch);
  bool release();
  bool set(int year, int month, int day, int hour, int minute, int second);

 private:
  bool write(int year, int month, int day, int hour, int minute, int second);
  TwoWire* bus_ = nullptr;
};

float readVcc();
const char* resetReason();  // why the board last started

}  // namespace onboard
