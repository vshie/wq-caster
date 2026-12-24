#pragma once
#include <Arduino_GFX_Library.h>

namespace display {

enum class Panel { SH8601, CO5300 };

// Detects the panel, starts it and allocates a full-screen buffer in PSRAM.
// `rotationDeg` is 0, 90, 180 or 270.
bool begin(int rotationDeg = 0);
Panel panel();
const char* panelName();
uint8_t panelId();

// Draw a complete frame into the canvas or its buffer, then call show().
Arduino_Canvas& canvas();
uint16_t* framebuffer();
void show();

void setRotation(int deg);  // takes effect from the next frame
int quarterTurns();         // the same setting, clockwise
// Sends pixels straight to the panel, not turned. Positions and sizes must be even.
void showPart(int x, int y, uint16_t* pixels, int w, int h);
void setBrightness(uint8_t level);

}  // namespace display
