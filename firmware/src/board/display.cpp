#include "display.h"

#include <algorithm>

#include "../pins.h"

namespace display {
namespace {

constexpr int kSize = 466;
constexpr uint8_t kSh8601Id = 0x86;

Arduino_OLED* g_panel = nullptr;
Arduino_Canvas* g_canvas = nullptr;
Panel g_type = Panel::CO5300;
uint8_t g_id = 0;
int g_rotation = 0;

void sendBits(uint8_t value) {
  for (int bit = 7; bit >= 0; --bit) {
    digitalWrite(PIN_LCD_SCLK, LOW);
    digitalWrite(PIN_LCD_D0, (value >> bit) & 1);
    delayMicroseconds(1);
    digitalWrite(PIN_LCD_SCLK, HIGH);
    delayMicroseconds(1);
  }
}

// Reads ID register 0xDA over one data line, before the QSPI driver takes the
// pins. The graphics library cannot read from the panel.
uint8_t readPanelId() {
  for (int pin : {PIN_LCD_D1, PIN_LCD_D2, PIN_LCD_D3, PIN_LCD_D0, PIN_LCD_SCLK}) {
    pinMode(pin, OUTPUT);
    digitalWrite(pin, pin == PIN_LCD_SCLK ? LOW : HIGH);
  }
  pinMode(PIN_LCD_CS, OUTPUT);
  digitalWrite(PIN_LCD_CS, HIGH);
  pinMode(PIN_LCD_RST, OUTPUT);
  digitalWrite(PIN_LCD_RST, HIGH);
  delay(20);
  digitalWrite(PIN_LCD_RST, LOW);
  delay(50);
  digitalWrite(PIN_LCD_RST, HIGH);
  delay(150);

  digitalWrite(PIN_LCD_CS, LOW);
  for (uint8_t b : {0x03, 0x00, 0xDA, 0x00}) sendBits(b);
  pinMode(PIN_LCD_D0, INPUT_PULLUP);
  uint8_t id = 0;
  for (int i = 0; i < 8; ++i) {
    digitalWrite(PIN_LCD_SCLK, LOW);
    delayMicroseconds(2);
    id = (id << 1) | digitalRead(PIN_LCD_D0);
    digitalWrite(PIN_LCD_SCLK, HIGH);
    delayMicroseconds(2);
  }
  digitalWrite(PIN_LCD_CS, HIGH);
  return id;
}

// Turns the square image in place by quarter turns, clockwise.
void turnBuffer(uint16_t* fb, int quarters) {
  constexpr int n = kSize - 1;
  if (quarters == 2) {
    std::reverse(fb, fb + kSize * kSize);
    return;
  }
  for (int y = 0; y < kSize / 2; ++y) {
    for (int x = y; x < n - y; ++x) {
      uint16_t &a = fb[y * kSize + x], &b = fb[x * kSize + n - y], &c = fb[(n - y) * kSize + n - x],
               &d = fb[(n - x) * kSize + y];
      const uint16_t t = a;
      if (quarters == 1) { a = d; d = c; c = b; b = t; }
      else { a = b; b = c; c = d; d = t; }
    }
  }
}

}  // namespace

bool begin(int rotationDeg) {
  g_id = readPanelId();
  g_type = g_id == kSh8601Id ? Panel::SH8601 : Panel::CO5300;

  auto* bus = new Arduino_ESP32QSPI(PIN_LCD_CS, PIN_LCD_SCLK, PIN_LCD_D0, PIN_LCD_D1, PIN_LCD_D2,
                                    PIN_LCD_D3);
  if (g_type == Panel::SH8601) {
    g_panel = new Arduino_SH8601(bus, PIN_LCD_RST, 0, kSize, kSize);
  } else {
    // The CO5300 glass starts 6 columns in.
    g_panel = new Arduino_CO5300(bus, PIN_LCD_RST, 0, kSize, kSize, 6, 0, 0, 0);
  }
  g_canvas = new Arduino_Canvas(kSize, kSize, g_panel);
  setRotation(rotationDeg);
  if (!g_canvas->begin()) return false;
  if (!g_canvas->getFramebuffer()) return false;
  g_canvas->fillScreen(RGB565_BLACK);
  g_canvas->flush();
  setBrightness(200);
  return true;
}

Panel panel() { return g_type; }
const char* panelName() { return g_type == Panel::SH8601 ? "SH8601" : "CO5300"; }
uint8_t panelId() { return g_id; }
Arduino_Canvas& canvas() { return *g_canvas; }
uint16_t* framebuffer() { return g_canvas->getFramebuffer(); }

void show() {
  if (g_rotation) turnBuffer(g_canvas->getFramebuffer(), g_rotation);
  g_canvas->flush();
}
void setRotation(int deg) { g_rotation = (deg / 90) & 3; }
int quarterTurns() { return g_rotation; }
void showPart(int x, int y, uint16_t* pixels, int w, int h) {
  g_panel->draw16bitRGBBitmap(x, y, pixels, w, h);
}
void setBrightness(uint8_t level) { g_panel->setBrightness(level); }

}  // namespace display
