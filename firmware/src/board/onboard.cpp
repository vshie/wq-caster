#include "onboard.h"

#include <Arduino.h>

#include <ctime>

#include "../pins.h"
#include "buses.h"

namespace onboard {
namespace {

bool writeReg(TwoWire& bus, uint8_t addr, uint8_t reg, uint8_t value) {
  buses::Lock lock;
  bus.beginTransmission(addr);
  bus.write(reg);
  bus.write(value);
  return bus.endTransmission() == 0;
}

bool readRegs(TwoWire& bus, uint8_t addr, uint8_t reg, uint8_t* out, size_t n) {
  buses::Lock lock;
  bus.beginTransmission(addr);
  bus.write(reg);
  if (bus.endTransmission(false) != 0) return false;
  if (bus.requestFrom(addr, n) != n) return false;
  for (size_t i = 0; i < n; ++i) out[i] = bus.read();
  return true;
}

// QMI8658 registers
constexpr uint8_t kWhoAmI = 0x00, kCtrl1 = 0x02, kCtrl2 = 0x03, kCtrl3 = 0x04, kCtrl5 = 0x06,
                  kCtrl7 = 0x08, kAccelX = 0x35, kReset = 0x60;
constexpr uint8_t kWhoAmIValue = 0x05;

constexpr uint8_t kRtcAddr = 0x51, kRtcControl1 = 0x00, kRtcSeconds = 0x04;

}  // namespace

bool Imu::begin(TwoWire& bus) {
  bus_ = &bus;
  addr_ = 0;
  for (uint8_t a : {0x6B, 0x6A}) {
    uint8_t id = 0;
    if (readRegs(bus, a, kWhoAmI, &id, 1) && id == kWhoAmIValue) addr_ = a;
    if (addr_) break;
  }
  if (!addr_) return false;
  writeReg(bus, addr_, kReset, 0xB0);
  delay(20);
  return writeReg(bus, addr_, kCtrl1, 0x40)      // address auto-increment, little-endian
         && writeReg(bus, addr_, kCtrl2, 0x28)   // +/-8 g, 28 Hz
         && writeReg(bus, addr_, kCtrl3, 0x58)   // +/-512 dps, 28 Hz
         && writeReg(bus, addr_, kCtrl5, 0x55)   // low-pass at 5.39% of 28 Hz on both
         && writeReg(bus, addr_, kCtrl7, 0x03);  // accelerometer and gyro on
}

bool Imu::read(core::Motion& out) {
  uint8_t raw[12];
  if (!addr_ || !readRegs(*bus_, addr_, kAccelX, raw, sizeof(raw))) return false;
  out = core::decodeMotion(raw);
  return true;
}

bool Clock::begin(TwoWire& bus) {
  uint8_t control;
  bus_ = readRegs(bus, kRtcAddr, kRtcControl1, &control, 1) ? &bus : nullptr;
  return bus_ != nullptr;
}

bool Clock::read(core::RtcTime& out) {
  uint8_t regs[7];
  if (!bus_ || !readRegs(*bus_, kRtcAddr, kRtcSeconds, regs, sizeof(regs))) return false;
  out = core::decodeRtc(regs);
  return true;
}

// Control_1: 24-hour mode and default crystal load, as the board already has
// external load capacitors. Bit 5 stops the clock.
bool Clock::release() { return bus_ && writeReg(*bus_, kRtcAddr, kRtcControl1, 0x00); }

bool Clock::set(int year, int month, int day, int hour, int minute, int second) {
  return release() && write(year, month, day, hour, minute, second);
}

bool Clock::setHeld(int64_t epoch) {
  if (!bus_ || !writeReg(*bus_, kRtcAddr, kRtcControl1, 0x20)) return false;
  const time_t t = epoch;
  tm c;
  gmtime_r(&t, &c);
  return write(c.tm_year + 1900, c.tm_mon + 1, c.tm_mday, c.tm_hour, c.tm_min, c.tm_sec);
}

bool Clock::write(int year, int month, int day, int hour, int minute, int second) {
  buses::Lock lock;
  bus_->beginTransmission(kRtcAddr);
  bus_->write(kRtcSeconds);
  bus_->write(core::binToBcd(second));  // also clears the clock-stopped flag
  bus_->write(core::binToBcd(minute));
  bus_->write(core::binToBcd(hour));
  bus_->write(core::binToBcd(day));
  bus_->write(0);  // weekday, unused
  bus_->write(core::binToBcd(month));
  bus_->write(core::binToBcd(year % 100));
  return bus_->endTransmission() == 0;
}

const char* resetReason() {
  switch (esp_reset_reason()) {
    case ESP_RST_POWERON: return "power on";
    case ESP_RST_BROWNOUT: return "brownout";
    case ESP_RST_PWR_GLITCH: return "power glitch";
    case ESP_RST_PANIC:
    case ESP_RST_CPU_LOCKUP: return "crash";
    case ESP_RST_SW: return "software restart";
    case ESP_RST_USB: return "USB reset";
    case ESP_RST_JTAG: return "JTAG reset";
    case ESP_RST_INT_WDT:
    case ESP_RST_TASK_WDT:
    case ESP_RST_WDT: return "watchdog";
    default: return "other";
  }
}

float readVcc() {
  uint32_t mv = 0;
  for (int i = 0; i < 16; ++i) mv += analogReadMilliVolts(PIN_BATTERY_ADC);
  return mv / 16.0f / 1000.0f * BATTERY_DIVIDER;
}

}  // namespace onboard
