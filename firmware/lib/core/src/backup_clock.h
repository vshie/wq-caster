// The carrier board's MCP7940N clock with a coin cell. Hardware-independent, so
// it is tested against a simulated chip.
#pragma once
#include "core.h"

namespace core {

// Access to the chip's registers, and to time since boot.
class ClockBus {
 public:
  virtual ~ClockBus() = default;
  virtual bool read(uint8_t reg, uint8_t* data, int n) = 0;
  virtual bool write(uint8_t reg, const uint8_t* data, int n) = 0;
  virtual int64_t bootMs() = 0;
  virtual void sleepMs(int ms) = 0;
};

class BackupClock {
 public:
  explicit BackupClock(ClockBus& bus) : bus_(bus) {}

  struct State {
    bool found = false;
    bool running = false;    // the oscillator is working
    bool cellInUse = false;  // set to keep time from the coin cell
    bool powerLost = false;  // main power has gone off since it was set
    RtcTime time{};          // valid only if it is running and makes sense
  };
  State state();

  // Waits up to 1.3 s for the clock to tick, to get better than a whole second.
  // Returns false if the clock is missing, stopped or was never set.
  bool readOffset(int64_t& utcOffsetMs);

  // Sets the clock, turns on the coin cell and checks that it runs. Takes 2 to 6 s.
  bool set(int64_t utcOffsetMs);

 private:
  bool waitForTick(int limitMs, int64_t& epoch, int64_t& bootMs);
  bool put(uint8_t reg, uint8_t value) { return bus_.write(reg, &value, 1); }

  ClockBus& bus_;
};

}  // namespace core
