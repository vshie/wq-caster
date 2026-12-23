// Runs on a computer: g++ -std=c++17 -Ilib/core/src lib/core/src/core.cpp test/test_core.cpp -o /tmp/t && /tmp/t
#include <cmath>
#include <cstdio>
#include <vector>

#include "core.h"

static int failures = 0;
#define CHECK(cond) \
  do { if (!(cond)) { std::printf("FAIL line %d: %s\n", __LINE__, #cond); ++failures; } } while (0)
static bool near(float a, float b, float tol) { return std::fabs(a - b) <= tol; }

static void depth() {
  CHECK(near(core::depthMetres(1013.25f, 1013.25f, core::kDensitySalt), 0, 1e-6f));
  CHECK(near(core::depthMetres(1114.16f, 1013.25f, core::kDensitySalt), 1.0f, 0.001f));
  CHECK(near(core::depthMetres(1111.02f, 1013.25f, core::kDensityFresh), 1.0f, 0.001f));
}

static void power() {
  CHECK(core::classifyPower(4.7f).external);
  CHECK(core::classifyPower(4.7f).percent == -1);
  CHECK(!core::classifyPower(4.2f).external);
  CHECK(core::batteryPercent(4.2f) == 100);
  CHECK(core::batteryPercent(3.8f) == 50);
  CHECK(core::batteryPercent(3.0f) == 0);
  int last = 0;
  for (float v = 3.2f; v < 4.3f; v += 0.01f) {
    const int p = core::batteryPercent(v);
    CHECK(p >= last && p <= 100);
    last = p;
  }
}

static void rtc() {
  CHECK(core::civilToEpoch(1970, 1, 1, 0, 0, 0) == 0);
  CHECK(core::civilToEpoch(2026, 12, 23, 19, 29, 42) == 1798054182);
  CHECK(core::civilToEpoch(2028, 2, 29, 0, 0, 0) == 1835395200);
  for (int i = 0; i < 100; ++i) CHECK(core::bcdToBin(core::binToBcd(i)) == i);
  const uint8_t good[7] = {0x42, 0x29, 0x19, 0x23, 0x03, 0x12, 0x26};
  CHECK(core::decodeRtc(good).valid && core::decodeRtc(good).epoch == 1798054182);
  uint8_t stopped[7] = {0xC2, 0x29, 0x19, 0x23, 0x03, 0x12, 0x26};
  CHECK(!core::decodeRtc(stopped).valid && core::decodeRtc(stopped).stopped);
  const uint8_t bad[7] = {0x42, 0x29, 0x19, 0x23, 0x03, 0x13, 0x26};
  CHECK(!core::decodeRtc(bad).valid);
}

static void motion() {
  const uint8_t raw[12] = {0x00, 0x10, 0x00, 0xF0, 0, 0, 0x40, 0x00, 0xC0, 0xFF, 0, 0x80};
  const auto m = core::decodeMotion(raw);
  CHECK(near(m.accel[0], 1, 1e-6f) && near(m.accel[1], -1, 1e-6f) && near(m.accel[2], 0, 1e-6f));
  CHECK(near(m.gyro[0], 1, 1e-6f) && near(m.gyro[1], -1, 1e-6f) && near(m.gyro[2], -512, 1e-3f));
}

static void rotation() {
  // A block right of centre must turn clockwise: right, bottom, left, top.
  constexpr int n = 41;
  std::vector<uint8_t> src(n * n, 0);
  for (int y = 18; y <= 22; ++y)
    for (int x = 30; x <= 34; ++x) src[y * n + x] = 255;
  std::vector<uint16_t> dst(n * n, 0xAAAA);
  const int expect[4][2] = {{32, 20}, {20, 32}, {8, 20}, {20, 8}};
  for (int q = 0; q < 4; ++q) {
    core::drawRotated(src.data(), n, q * 1.5707963f, dst.data(), n, 255, 255, 255);
    for (int k = 0; k < 4; ++k) {
      const uint16_t v = dst[expect[k][1] * n + expect[k][0]];
      CHECK(k == q ? v > 0xF000 : v == 0);
    }
  }
}

static void intervals() {
  core::IntervalStats s(200000);
  for (int i = 0; i < 10; ++i) s.tick(1000 + i * 200000LL);
  CHECK(s.missed() == 0 && s.worstJitterUs() == 0 && near(s.rateHz(), 5, 1e-3f));
  s.tick(1000 + 11 * 200000LL);
  CHECK(s.missed() == 1 && s.worstJitterUs() == 200000);
}

int main() {
  depth(); power(); rtc(); motion(); rotation(); intervals();
  std::printf(failures ? "%d checks failed\n" : "All checks passed\n", failures);
  return failures != 0;
}
