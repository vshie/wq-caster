#include "spinner.h"

#include <Arduino.h>
#include <esp_heap_caps.h>

#include <algorithm>

#include "display.h"
#include "screens.h"

namespace spinner {
namespace {

// The panel needs even starts and sizes, so the square is one pixel larger than
// the logo on each side.
constexpr int kSize = ui::kSpinSize, kStart = (ui::kScreen - kSize) / 2, kRows = 16;
static_assert(kSize % 2 == 0 && kStart % 2 == 0 && kRows % 2 == 0);

int64_t g_drawUs = 0, g_sendUs = 0;
int g_frames = 0;

}  // namespace

void draw(float angle) {
  // Internal memory: going through the PSRAM frame buffer took most of the time.
  static uint16_t* strip = static_cast<uint16_t*>(
      heap_caps_malloc(kSize * kRows * sizeof(uint16_t), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
  if (!strip) {
    ui::drawCasting(display::framebuffer(), angle, "", false);
    display::show();
    return;
  }
  angle += display::quarterTurns() * HALF_PI;
  for (int y = 0; y < kSize; y += kRows) {
    const int rows = std::min(kRows, kSize - y);
    const int64_t t0 = esp_timer_get_time();
    ui::drawSpinRows(strip, angle, y, rows);
    const int64_t t1 = esp_timer_get_time();
    display::showPart(kStart, kStart + y, strip, kSize, rows);
    g_drawUs += t1 - t0;
    g_sendUs += esp_timer_get_time() - t1;
  }
  ++g_frames;
}

void timing(float& drawMs, float& sendMs) {
  const float n = std::max(1, g_frames) * 1000.0f;
  drawMs = g_drawUs / n;
  sendMs = g_sendUs / n;
  g_drawUs = g_sendUs = g_frames = 0;
}

}  // namespace spinner
