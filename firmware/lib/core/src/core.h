// Hardware-independent logic. Must not include Arduino headers, so that it can
// be tested on a computer (see test/test_core.cpp).
#pragma once
#include <cstddef>
#include <cstdint>

namespace core {

constexpr float kDensityFresh = 997.0f;
constexpr float kDensitySalt = 1029.0f;

// Depth in metres from absolute pressures in mbar and density in kg/m^3.
float depthMetres(float pressureMbar, float surfaceMbar, float density);

// The board cannot sense battery voltage while external power is connected.
struct Power {
  bool external;
  float volts;    // NAN when external
  int percent;    // -1 when external
};
Power classifyPower(float vccVolts);
int batteryPercent(float volts);

uint8_t bcdToBin(uint8_t v);
uint8_t binToBcd(uint8_t v);

// PCF85063 time registers 0x04..0x0A.
struct RtcTime {
  bool valid;       // false if the clock stopped or a field is out of range
  bool stopped;     // oscillator-stop flag
  int64_t epoch;    // UTC seconds, valid only when `valid`
};
RtcTime decodeRtc(const uint8_t regs[7]);
int64_t civilToEpoch(int year, int month, int day, int hour, int minute, int second);

// QMI8658 raw little-endian block AX..GZ at +/-8 g and +/-512 dps.
struct Motion {
  float accel[3];
  float gyro[3];
};
Motion decodeMotion(const uint8_t raw[12]);

// Rotates a square 8-bit coverage image about its centre into `dst` (RGB565,
// `dstStride` pixels per row), blending `r,g,b` over black. Angle in radians.
void drawRotated(const uint8_t* src, int size, float angle, uint16_t* dst, int dstStride,
                 uint8_t r, uint8_t g, uint8_t b);
// The same, for `rows` rows from `firstRow`, which is written to the start of `dst`.
void drawRotatedRows(const uint8_t* src, int size, float angle, int firstRow, int rows,
                     uint16_t* dst, int dstStride, uint8_t r, uint8_t g, uint8_t b);

// Timing of a periodic task.
class IntervalStats {
 public:
  explicit IntervalStats(uint32_t periodUs) : period_(periodUs) {}
  void tick(int64_t nowUs);
  uint32_t count() const { return count_; }
  uint32_t missed() const { return missed_; }
  uint32_t worstJitterUs() const { return worst_; }
  float rateHz() const;

 private:
  uint32_t period_;
  int64_t first_ = 0;
  int64_t last_ = 0;
  uint32_t count_ = 0;
  uint32_t missed_ = 0;
  uint32_t worst_ = 0;
};

}  // namespace core
