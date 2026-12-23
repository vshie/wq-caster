#pragma once
#include <Arduino_GFX_Library.h>

namespace display {

enum class Panel { SH8601, CO5300 };

// Detects the panel, starts it and allocates a full-screen buffer in PSRAM.
bool begin();
Panel panel();
const char* panelName();
uint8_t panelId();

// Draw here, then call show().
Arduino_Canvas& canvas();
void show();

// Fills the screen with the logo turned by `angle` radians, clockwise.
void drawLogo(float angle);
void setBrightness(uint8_t level);

}  // namespace display
