// Pin map for the Waveshare ESP32-S3-Touch-AMOLED-1.43.
#pragma once

constexpr int PIN_LCD_CS = 9;
constexpr int PIN_LCD_SCLK = 10;
constexpr int PIN_LCD_D0 = 11;
constexpr int PIN_LCD_D1 = 12;
constexpr int PIN_LCD_D2 = 13;
constexpr int PIN_LCD_D3 = 14;
constexpr int PIN_LCD_RST = 21;

constexpr int PIN_SD_D3 = 38;
constexpr int PIN_SD_CMD = 39;
constexpr int PIN_SD_D0 = 40;
constexpr int PIN_SD_CLK = 41;

// GPIO4 reads the VCC rail through a 200k/100k divider.
constexpr int PIN_BATTERY_ADC = 4;
constexpr float BATTERY_DIVIDER = 3.0f;

// Onboard I2C: IMU, clock, touch. Also on the 4-pin I2C socket.
constexpr int PIN_ONBOARD_SDA = 47;
constexpr int PIN_ONBOARD_SCL = 48;

// Probe I2C on the 4-pin UART socket. SCL is on TX because the boot ROM prints
// on TX at reset, and clock activity with SDA high cannot start an I2C message.
constexpr int PIN_PROBE_SDA = 44;
constexpr int PIN_PROBE_SCL = 43;
