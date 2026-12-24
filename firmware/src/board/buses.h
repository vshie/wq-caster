#pragma once
#include <Wire.h>

#include <vector>

namespace buses {

struct Scan {
  std::vector<uint8_t> probe;    // UART socket
  std::vector<uint8_t> onboard;  // main board and I2C socket
  bool shared = false;           // sensors found on the I2C socket instead
};

// Starts both buses and works out which socket the sensors are on. The sensors
// always end up on `Wire`, because the Keller library can only use that.
Scan begin();
// Hold this while talking to a chip on either bus. The Wire library keeps one
// receive buffer per bus, so two tasks reading at once would mix up their data.
class Lock {
 public:
  Lock();
  ~Lock();
  Lock(const Lock&) = delete;
};
// The bus with the IMU and clock.
TwoWire& onboard();

}  // namespace buses
