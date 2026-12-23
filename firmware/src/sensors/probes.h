// Blue Robotics pressure and temperature sensors, detected by address.
#pragma once
#include <Arduino.h>

#include "files.h"

namespace probes {

enum class Pressure { None, Bar30, Bar02, KellerLD };
enum class Temperature { None, CelsiusR3, CelsiusR1R2 };

struct Reading {
  float pressureMbar = NAN;
  float pressureTempC = NAN;
  float tempC = NAN;
};

// Uses the global `Wire`, which must already be started on the probe pins: the
// Keller library cannot use any other bus.
void begin(core::PressureChoice choice = core::PressureChoice::Auto);
// Look again for a sensor that was missing. Return true once it is present.
bool findPressure();
bool findTemperature();
Pressure pressureType();
Temperature temperatureType();
const char* pressureName();
const char* temperatureName();

// Takes up to about 50 ms. Failed or missing sensors leave NAN.
Reading read();

}  // namespace probes
