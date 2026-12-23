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
// The bus with the IMU and clock.
TwoWire& onboard();

}  // namespace buses
