#include "core.h"

#include <cmath>

namespace core {

float depthMetres(float pressureMbar, float surfaceMbar, float density) {
  return (pressureMbar - surfaceMbar) * 100.0f / (density * 9.80665f);
}

int batteryPercent(float volts) {
  // Approximate resting curve for a single lithium-ion cell.
  static const struct { float v; int pct; } curve[] = {
      {3.30f, 0}, {3.50f, 5}, {3.60f, 12}, {3.70f, 30}, {3.80f, 50},
      {3.90f, 65}, {4.00f, 79}, {4.10f, 91}, {4.18f, 100}};
  constexpr int n = sizeof(curve) / sizeof(curve[0]);
  if (volts <= curve[0].v) return 0;
  for (int i = 1; i < n; ++i) {
    if (volts <= curve[i].v) {
      const float f = (volts - curve[i - 1].v) / (curve[i].v - curve[i - 1].v);
      return static_cast<int>(std::lround(curve[i - 1].pct + f * (curve[i].pct - curve[i - 1].pct)));
    }
  }
  return 100;
}

Power classifyPower(float vccVolts) {
  // A lithium cell never exceeds 4.2 V. USB minus its diode stays above 4.4 V.
  if (vccVolts > 4.4f) return {true, NAN, -1};
  return {false, vccVolts, batteryPercent(vccVolts)};
}

uint8_t bcdToBin(uint8_t v) { return (v >> 4) * 10 + (v & 0x0F); }
uint8_t binToBcd(uint8_t v) { return ((v / 10) << 4) | (v % 10); }

int64_t civilToEpoch(int year, int month, int day, int hour, int minute, int second) {
  // Days since 1970-01-01 in the proleptic Gregorian calendar.
  const int y = month <= 2 ? year - 1 : year;
  const int era = (y >= 0 ? y : y - 399) / 400;
  const int yoe = y - era * 400;
  const int doy = (153 * (month + (month > 2 ? -3 : 9)) + 2) / 5 + day - 1;
  const int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  const int64_t days = static_cast<int64_t>(era) * 146097 + doe - 719468;
  return days * 86400 + hour * 3600 + minute * 60 + second;
}

RtcTime decodeRtc(const uint8_t r[7]) {
  RtcTime t{};
  t.stopped = r[0] & 0x80;
  const int s = bcdToBin(r[0] & 0x7F), mi = bcdToBin(r[1] & 0x7F), h = bcdToBin(r[2] & 0x3F);
  const int d = bcdToBin(r[3] & 0x3F), mo = bcdToBin(r[5] & 0x1F), y = 2000 + bcdToBin(r[6]);
  const bool inRange = s < 60 && mi < 60 && h < 24 && d >= 1 && d <= 31 && mo >= 1 && mo <= 12;
  t.valid = !t.stopped && inRange;
  if (inRange) t.epoch = civilToEpoch(y, mo, d, h, mi, s);
  return t;
}

Motion decodeMotion(const uint8_t raw[12]) {
  Motion m{};
  for (int i = 0; i < 6; ++i) {
    const int16_t v = static_cast<int16_t>(raw[2 * i] | (raw[2 * i + 1] << 8));
    if (i < 3) {
      m.accel[i] = v / 4096.0f;
    } else {
      m.gyro[i - 3] = v / 64.0f;
    }
  }
  return m;
}

void drawRotated(const uint8_t* src, int size, float angle, uint16_t* dst, int dstStride,
                 uint8_t r, uint8_t g, uint8_t b) {
  drawRotatedRows(src, size, angle, 0, size, dst, dstStride, r, g, b);
}

void drawRotatedRows(const uint8_t* src, int size, float angle, int firstRow, int rows,
                     uint16_t* dst, int dstStride, uint8_t r, uint8_t g, uint8_t b) {
  uint16_t lut[256];
  for (int a = 0; a < 256; ++a) {
    lut[a] = ((r * a / 255) >> 3) << 11 | ((g * a / 255) >> 2) << 5 | ((b * a / 255) >> 3);
  }
  // 16.16 fixed point, sampling the source with bilinear interpolation.
  const int32_t c = static_cast<int32_t>(std::lround(std::cos(angle) * 65536));
  const int32_t s = static_cast<int32_t>(std::lround(std::sin(angle) * 65536));
  const int32_t half = (size - 1) * 32768;
  const int64_t mid = size - 1;
  for (int y = firstRow; y < firstRow + rows; ++y) {
    const int64_t dy = 2 * y - mid;
    int32_t u = static_cast<int32_t>((-mid * c + dy * s) / 2) + half;
    int32_t v = static_cast<int32_t>((mid * s + dy * c) / 2) + half;
    uint16_t* row = dst + (y - firstRow) * dstStride;
    for (int x = 0; x < size; ++x, u += c, v -= s) {
      const int32_t ix = u >> 16, iy = v >> 16;
      if (ix < 0 || iy < 0 || ix >= size - 1 || iy >= size - 1) {
        row[x] = 0;
        continue;
      }
      const int fx = (u >> 8) & 0xFF, fy = (v >> 8) & 0xFF;
      const uint8_t* p = src + iy * size + ix;
      const int top = p[0] * (256 - fx) + p[1] * fx;
      const int bottom = p[size] * (256 - fx) + p[size + 1] * fx;
      row[x] = lut[(top * (256 - fy) + bottom * fy) >> 16];
    }
  }
}

void IntervalStats::tick(int64_t nowUs) {
  if (count_ == 0) {
    first_ = nowUs;
  } else {
    const int64_t gap = nowUs - last_;
    const int64_t off = gap > period_ ? gap - period_ : period_ - gap;
    if (off > worst_) worst_ = static_cast<uint32_t>(off);
    const int64_t periods = (gap + period_ / 2) / period_;
    if (periods > 1) missed_ += static_cast<uint32_t>(periods - 1);
  }
  last_ = nowUs;
  ++count_;
}

float IntervalStats::rateHz() const {
  if (count_ < 2 || last_ == first_) return 0;
  return (count_ - 1) * 1e6f / static_cast<float>(last_ - first_);
}

}  // namespace core
