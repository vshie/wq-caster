// The two caster screens, drawn into an RGB565 buffer. Hardware-independent, so
// they can be rendered on a computer (test/render_screens.cpp).
#pragma once
#include <cstdint>
#include <string>

namespace ui {

constexpr int kScreen = 466;

struct SurfaceView {
  std::string name{};     // empty until set up
  float tempC = 0;   // NAN when missing
  float depthM = 0;  // NAN when missing
  bool imperial = false;
  std::string time{};     // "14:32:05", or empty when not synced
  int64_t uptimeS = 0;
  std::string battery{};  // "71% battery" or "External power"
  std::string water{};    // "Salt"
  int casts = 0;
  std::string warning{};  // most important problem, shown instead of the battery
  std::string ssid{};     // empty while Wi-Fi is off
  std::string address{};
  int shiftX = 0, shiftY = 0;  // moved a little over time to limit burn-in
};

void drawSurface(uint16_t* fb, const SurfaceView& v);

// `caption` is drawn under the logo, for example "NOT RECORDING".
void drawCasting(uint16_t* fb, float angle, const std::string& caption, bool alert);

// Part of the spinning logo without a caption: `rows` rows from `y` of a square
// of kSpinSize pixels in the middle of the screen.
constexpr int kSpinSize = 362;
void drawSpinRows(uint16_t* out, float angle, int y, int rows);

// One or two centred lines, for start-up and "Saved".
void drawMessage(uint16_t* fb, const std::string& title, const std::string& detail);

}  // namespace ui
