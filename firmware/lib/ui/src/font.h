#pragma once
#include <cstdint>

namespace ui {

struct Glyph {
  uint16_t code;
  uint8_t w, h;
  int8_t left, top;
  uint8_t advance;
  uint32_t offset;
};
struct Font {
  const Glyph* glyphs;
  int count;
  const uint8_t* data;
  int height;
};
extern const Font kBig, kMedium, kSmall;

}  // namespace ui
