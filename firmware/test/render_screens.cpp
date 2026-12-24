// Writes the screens to a PPM image. Build: see README.md.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

#include "screens.h"

int main(int argc, char** argv) {
  using namespace ui;
  constexpr int n = 6;
  std::vector<std::vector<uint16_t>> s(n, std::vector<uint16_t>(kScreen * kScreen, 0xF81F));
  SurfaceView v{"Reef 1", 14.2578f, -0.001f};
  v.time = "14:32:05"; v.battery = "71% battery"; v.water = "Salt"; v.casts = 12;
  v.ssid = "WQ-Caster-7F3A"; v.address = "192.168.4.1";
  drawSurface(s[0].data(), v);
  v = {"", -1.5f, NAN};
  v.uptimeS = 7500; v.battery = "external power"; v.water = "Custom"; v.casts = 1;
  v.warning = "No depth sensor";
  drawSurface(s[1].data(), v);
  v = {"WWWWWWWWWWWWWWWWWWWWWWWW", 28.75f, 123.45f, true};
  v.ssid = "A-Very-Long-Network-Name-Of-32-C"; v.address = "192.168.4.1"; v.casts = 1234;
  v.uptimeS = 60; v.battery = "100% battery"; v.water = "Fresh"; v.warning = "No SD card";
  drawSurface(s[2].data(), v);
  drawCasting(s[3].data(), 0.8f, "", false);
  drawCasting(s[4].data(), 0, "NOT RECORDING", true);
  drawMessage(s[5].data(), "Cast saved", "12.4 m, 3 min");
  // The logo sent in strips must match the full-screen version.
  constexpr int kRows = 16, kStart = (kScreen - kSpinSize) / 2;
  std::vector<uint16_t> strips(kScreen * kScreen, 0), part(kSpinSize * kRows);
  for (int y = 0; y < kSpinSize; y += kRows) {
    const int rows = std::min(kRows, kSpinSize - y);
    drawSpinRows(part.data(), 0.8f, y, rows);
    for (int r = 0; r < rows; ++r)
      std::copy_n(&part[r * kSpinSize], kSpinSize, &strips[(kStart + y + r) * kScreen + kStart]);
  }
  if (strips != s[3]) {
    std::printf("The strips do not match the full logo\n");
    return 1;
  }
  FILE* f = std::fopen(argc > 1 ? argv[1] : "screens.ppm", "wb");
  std::fprintf(f, "P6 %d %d 255\n", kScreen * 3, kScreen * 2);
  for (int y = 0; y < kScreen * 2; ++y)
    for (int x = 0; x < kScreen * 3; ++x) {
      const int px = x % kScreen, py = y % kScreen;
      const uint16_t p = s[y / kScreen * 3 + x / kScreen][py * kScreen + px];
      unsigned char c[3] = {uint8_t((p >> 11) << 3), uint8_t(((p >> 5) & 63) << 2), uint8_t((p & 31) << 3)};
      // Shade everything outside the round glass, so clipped text is obvious.
      if (std::hypot(px - 232.5, py - 232.5) > 233) c[0] = c[1] = c[2] = 90 + c[0] / 2;
      std::fwrite(c, 1, 3, f);
    }
  std::fclose(f);
}
