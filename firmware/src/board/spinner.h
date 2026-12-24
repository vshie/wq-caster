// The spinning logo, sent to the screen without a full-screen buffer.
#pragma once
#include <cstdint>

namespace spinner {

// Draws one frame. Only the logo's square is touched, so show a complete frame
// with ui::drawCasting() first. Follows the display's rotation setting.
void draw(float angle);

// Average time per frame spent drawing and sending since the last call.
void timing(float& drawMs, float& sendMs);

}  // namespace spinner
