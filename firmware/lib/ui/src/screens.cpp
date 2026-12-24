#include "screens.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "core.h"
#include "font.h"
#include "logo_data.h"

namespace ui {
namespace {

struct Colour { uint8_t r, g, b; };
int g_dx = 0, g_dy = 0;  // offset for all text

constexpr Colour kWhite{255, 255, 255}, kGrey{165, 172, 178}, kBlue{kLogoR, kLogoG, kLogoB},
    kYellow{254, 221, 0};

const Glyph* find(const Font& f, uint16_t code) {
  for (int i = 0; i < f.count; ++i)
    if (f.glyphs[i].code == code) return &f.glyphs[i];
  return nullptr;
}

// Decodes ASCII and two-byte UTF-8, which is enough for the degree sign.
uint16_t next(const std::string& s, size_t& i) {
  const uint8_t c = s[i++];
  if ((c & 0xE0) == 0xC0 && i < s.size()) return ((c & 0x1F) << 6) | (s[i++] & 0x3F);
  return c;
}

int width(const Font& f, const std::string& s) {
  int w = 0;
  for (size_t i = 0; i < s.size();)
    if (const Glyph* g = find(f, next(s, i))) w += g->advance;
  return w;
}

void text(uint16_t* fb, const Font& f, int x, int y, const std::string& s, Colour c) {
  for (size_t i = 0; i < s.size();) {
    const Glyph* g = find(f, next(s, i));
    if (!g) continue;
    for (int gy = 0; gy < g->h; ++gy) {
      for (int gx = 0; gx < g->w; ++gx) {
        const int px = x + g->left + gx + g_dx, py = y + g->top + gy + g_dy;
        const int a = f.data[g->offset + gy * g->w + gx];
        if (!a || px < 0 || py < 0 || px >= kScreen || py >= kScreen) continue;
        fb[py * kScreen + px] = ((c.r * a / 255) >> 3) << 11 | ((c.g * a / 255) >> 2) << 5 |
                                ((c.b * a / 255) >> 3);
      }
    }
    x += g->advance;
  }
}

void centred(uint16_t* fb, const Font& f, int y, const std::string& s, Colour c) {
  text(fb, f, (kScreen - width(f, s)) / 2, y, s, c);
}

// A large number followed by a smaller unit, centred as one item.
void reading(uint16_t* fb, int y, const std::string& number, const std::string& unit, Colour c) {
  constexpr int gap = 10;
  const int total = width(kBig, number) + gap + width(kMedium, unit);
  const int x = (kScreen - total) / 2;
  text(fb, kBig, x, y, number, c);
  text(fb, kMedium, x + width(kBig, number) + gap, y + 35, unit, kGrey);
}

std::string fixed(float v, int digits) {
  if (!std::isfinite(v)) return "--";
  char b[24];
  std::snprintf(b, sizeof(b), "%.*f", digits, static_cast<double>(v));
  // Avoid showing "-0.00".
  bool zero = true;
  for (const char* p = b; *p; ++p) zero = zero && (*p == '-' || *p == '0' || *p == '.');
  return zero && b[0] == '-' ? b + 1 : b;
}

std::string shorten(const Font& f, std::string s, int limit) {
  if (width(f, s) <= limit) return s;
  while (!s.empty() && width(f, s + "...") > limit) s.pop_back();
  return s + "...";
}

void clear(uint16_t* fb) { std::fill(fb, fb + kScreen * kScreen, 0); }

}  // namespace

void drawSurface(uint16_t* fb, const SurfaceView& v) {
  clear(fb);
  g_dx = v.shiftX;
  g_dy = v.shiftY;
  if (!v.time.empty()) {
    centred(fb, kMedium, 48, v.time, kWhite);
  } else {
    char b[48];
    const int64_t m = v.uptimeS / 60;
    if (m >= 60) std::snprintf(b, sizeof(b), "On for %d h %02d min", int(m / 60), int(m % 60));
    else std::snprintf(b, sizeof(b), "On for %d min", int(m));
    centred(fb, kSmall, 40, "Time not set", kYellow);
    centred(fb, kSmall, 70, b, kGrey);
  }
  reading(fb, 106, fixed(v.imperial ? v.tempC * 1.8f + 32 : v.tempC, 2), v.imperial ? "°F" : "°C",
          kWhite);
  reading(fb, 204, fixed(v.imperial ? v.depthM * 3.28084f : v.depthM, 2), v.imperial ? "ft" : "m",
          kBlue);
  const std::string casts = v.casts == 1 ? "1 cast" : std::to_string(v.casts) + " casts";
  // With a name, the facts share one line.
  if (v.name.empty()) centred(fb, kSmall, 308, v.water + " water, " + casts, kGrey);
  else centred(fb, kSmall, 306, shorten(kSmall, v.name, 390), kWhite);
  if (v.warning.empty())
    centred(fb, kSmall, 340, v.name.empty() ? v.battery : shorten(kSmall, v.water + ", " + casts + ", " + v.battery, 384), kGrey);
  else centred(fb, kSmall, 340, v.warning, kYellow);
  if (!v.ssid.empty()) {
    centred(fb, kSmall, 376, shorten(kSmall, v.ssid, 310), kWhite);
    centred(fb, kSmall, 406, v.address, kGrey);
  }
  g_dx = g_dy = 0;
}

void drawCasting(uint16_t* fb, float angle, const std::string& caption, bool alert) {
  clear(fb);
  constexpr int margin = (kScreen - kLogoSize) / 2;
  core::drawRotated(kLogoAlpha, kLogoSize, angle, fb + margin * kScreen + margin, kScreen, kLogoR,
                    kLogoG, kLogoB);
  // The logo's open centre holds the caption, two short lines at most.
  const size_t space = caption.find(' ');
  if (caption.empty()) return;
  const Colour c = alert ? kYellow : kWhite;
  if (space == std::string::npos) {
    centred(fb, kSmall, 217, caption, c);
  } else {
    centred(fb, kSmall, 200, caption.substr(0, space), c);
    centred(fb, kSmall, 232, caption.substr(space + 1), c);
  }
}

void drawSpinRows(uint16_t* out, float angle, int y, int rows) {
  constexpr int edge = (kSpinSize - kLogoSize) / 2;
  static_assert(edge >= 0 && (kSpinSize - kLogoSize) % 2 == 0);
  std::fill(out, out + kSpinSize * rows, 0);
  const int first = std::max(y, edge), last = std::min(y + rows, edge + kLogoSize);
  if (first >= last) return;
  core::drawRotatedRows(kLogoAlpha, kLogoSize, angle, first - edge, last - first,
                        out + (first - y) * kSpinSize + edge, kSpinSize, kLogoR, kLogoG, kLogoB);
}

void drawMessage(uint16_t* fb, const std::string& title, const std::string& detail) {
  clear(fb);
  centred(fb, kSmall, 196, title, kWhite);
  centred(fb, kSmall, 236, detail, kGrey);
}

}  // namespace ui
