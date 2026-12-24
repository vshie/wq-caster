#include "probes.h"

#include <KellerLD.h>
#include <MS5837.h>
#include <TMP119.h>
#include <TSYS01.h>
#include <Wire.h>

#include "../board/buses.h"

namespace probes {
namespace {

constexpr uint8_t kAddrTmp119 = 0x48, kAddrTsys01 = 0x77, kAddrMs5837 = 0x76, kAddrKeller = 0x40;

MS5837 g_bar30;
KellerLD g_keller;
TMP119 g_tmp119(kAddrTmp119, &Wire);
TSYS01 g_tsys01(&Wire);
Pressure g_pressure = Pressure::None;
Temperature g_temperature = Temperature::None;
core::PressureChoice g_choice = core::PressureChoice::Auto;

bool answers(uint8_t addr) {
  Wire.beginTransmission(addr);
  return Wire.endTransmission() == 0;
}

}  // namespace

bool findPressure() {
  buses::Lock lock;
  using core::PressureChoice;
  g_pressure = Pressure::None;
  if (g_choice != PressureChoice::BarXT && answers(kAddrMs5837) && g_bar30.init(Wire)) {
    if (g_choice == PressureChoice::Bar30) g_bar30.setModel(MS5837::MS5837_30BA);
    if (g_choice == PressureChoice::Bar02) g_bar30.setModel(MS5837::MS5837_02BA);
    g_pressure = g_bar30.getModel() == MS5837::MS5837_02BA ? Pressure::Bar02 : Pressure::Bar30;
  } else if ((g_choice == PressureChoice::Auto || g_choice == PressureChoice::BarXT) &&
             answers(kAddrKeller)) {
    g_keller.init();
    if (g_keller.isInitialized()) g_pressure = Pressure::KellerLD;
  }
  return g_pressure != Pressure::None;
}

bool findTemperature() {
  buses::Lock lock;
  g_temperature = Temperature::None;
  if (answers(kAddrTmp119) && g_tmp119.init()) {
    // 8 readings averaged every 125 ms: a fresh, quieter value for each 200 ms row.
    g_tmp119.setAveraging(TMP119_AVERAGE_8X);
    g_temperature = Temperature::CelsiusR3;
  } else if (answers(kAddrTsys01) && g_tsys01.init()) {
    g_temperature = Temperature::CelsiusR1R2;
  }
  return g_temperature != Temperature::None;
}

void begin(core::PressureChoice choice) {
  g_choice = choice;
  findPressure();
  findTemperature();
}

Pressure pressureType() { return g_pressure; }
Temperature temperatureType() { return g_temperature; }

const char* pressureName() {
  switch (g_pressure) {
    case Pressure::Bar30: return "Bar30";
    case Pressure::Bar02: return "Bar02";
    case Pressure::KellerLD: return "BarXT";
    default: return "none";
  }
}

const char* temperatureName() {
  switch (g_temperature) {
    case Temperature::CelsiusR3: return "Celsius R3";
    case Temperature::CelsiusR1R2: return "Celsius R1/R2";
    default: return "none";
  }
}

Reading read() {
  buses::Lock lock;
  // The libraries do not report a sensor that has stopped answering, so check
  // that each one is there before trusting its values.
  Reading r;
  if (g_temperature == Temperature::CelsiusR3 && answers(kAddrTmp119)) {
    g_tmp119.read();
    r.tempC = g_tmp119.temperature();
  } else if (g_temperature == Temperature::CelsiusR1R2 && answers(kAddrTsys01)) {
    g_tsys01.read();
    r.tempC = g_tsys01.temperature();
  }

  if (g_pressure == Pressure::KellerLD) {
    if (answers(kAddrKeller) && g_keller.read()) {
      r.pressureMbar = g_keller.pressure();
      r.pressureTempC = g_keller.temperature();
    }
  } else if (g_pressure != Pressure::None && answers(kAddrMs5837)) {
    g_bar30.read();
    r.pressureMbar = g_bar30.pressure();
    r.pressureTempC = g_bar30.temperature();
  }
  return r;
}

}  // namespace probes
