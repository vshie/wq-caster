// Board bring-up (milestone 1, and the 5 Hz timing check from milestone 2).
//
// Tests every part of the board once, then samples all sensors at 5 Hz. Results
// appear on the screen, on USB serial and in /bringup on the SD card.
#include <Arduino.h>
#include <Wire.h>
#include <esp_system.h>

#include <vector>

#include "board/display.h"
#include "board/onboard.h"
#include "core.h"
#include "pins.h"
#include "sensors/probes.h"
#include "storage/sdcard.h"

namespace {

constexpr uint32_t kPeriodMs = 200;
constexpr uint32_t kReportEveryMs = 30000;
constexpr uint32_t kScreenMs = 8000;
constexpr uint32_t kMaxRows = 5 * 60 * 60;  // one hour of samples

struct Row {
  int64_t bootUs;
  probes::Reading probe;
  core::Motion motion;
  bool motionOk;
  float vcc;
};

struct Findings {
  bool display = false, imu = false, clock = false, clockTicks = false, sd = false;
  bool probesOnMainBus = false;
  bool clockKeptTime = false;
  float sdSpeed = 0;
  uint32_t sdWorstMs = 0;
  std::vector<uint8_t> probeBus, mainBus;
};

struct Counters {
  uint32_t pressureFails = 0, tempFails = 0, imuFails = 0, queueFull = 0;
};

Findings g_found;
onboard::Imu g_imu;
onboard::Clock g_clock;
QueueHandle_t g_rows;
SemaphoreHandle_t g_lock;  // guards g_latest, g_timing, g_counters, g_fps, g_surface
Row g_latest{};
bool g_haveRow = false;
core::IntervalStats g_timing(kPeriodMs * 1000);
Counters g_counters;
float g_fps = 0;
float g_surface = NAN;
bool g_sdLogging = false;

TwoWire& mainBus() { return g_found.probesOnMainBus ? Wire : Wire1; }

std::vector<uint8_t> scan(TwoWire& bus) {
  std::vector<uint8_t> found;
  for (uint8_t a = 0x08; a < 0x78; ++a) {
    bus.beginTransmission(a);
    if (bus.endTransmission() == 0) found.push_back(a);
  }
  return found;
}

bool hasProbe(const std::vector<uint8_t>& addrs) {
  for (uint8_t a : addrs)
    if (a == 0x40 || a == 0x48 || a == 0x76 || a == 0x77) return true;
  return false;
}

String hexList(const std::vector<uint8_t>& addrs) {
  if (addrs.empty()) return "nothing found";
  String s;
  for (uint8_t a : addrs) {
    char b[8];
    snprintf(b, sizeof(b), "%s0x%02X", s.isEmpty() ? "" : " ", a);
    s += b;
  }
  return s;
}

void startBuses() {
  Wire.begin(PIN_PROBE_SDA, PIN_PROBE_SCL, 100000);
  Wire1.begin(PIN_ONBOARD_SDA, PIN_ONBOARD_SCL, 400000);
  Wire.setTimeOut(20);
  Wire1.setTimeOut(20);
  g_found.probeBus = scan(Wire);
  g_found.mainBus = scan(Wire1);
  if (!hasProbe(g_found.probeBus) && hasProbe(g_found.mainBus)) {
    // Sensors are plugged into the I2C socket. The Keller library needs them on
    // `Wire`, so move `Wire` to the main bus and share it with the IMU and clock.
    g_found.probesOnMainBus = true;
    Wire.end();
    Wire1.end();
    Wire.begin(PIN_ONBOARD_SDA, PIN_ONBOARD_SCL, 100000);
    Wire.setTimeOut(20);
  }
}

void checkClock() {
  g_found.clock = g_clock.begin(mainBus());
  core::RtcTime before{}, after{};
  if (!g_found.clock || !g_clock.read(before)) return;
  g_found.clockKeptTime = !before.stopped;
  // Start it from a known date. After a real power-off, a clock still counting
  // from here shows that a backup supply is fitted.
  if (before.stopped) g_clock.set(2000, 1, 1, 0, 0, 0);
  g_clock.read(before);
  delay(2100);
  g_clock.read(after);
  g_found.clockTicks = !after.stopped && after.epoch > before.epoch;
}

const char* resetReason() {
  switch (esp_reset_reason()) {
    case ESP_RST_POWERON: return "power on";
    case ESP_RST_BROWNOUT: return "brownout";
    case ESP_RST_PANIC: return "crash";
    case ESP_RST_SW: return "software restart";
    case ESP_RST_INT_WDT:
    case ESP_RST_TASK_WDT:
    case ESP_RST_WDT: return "watchdog";
    default: return "other";
  }
}

String report() {
  xSemaphoreTake(g_lock, portMAX_DELAY);
  const Row row = g_latest;
  const core::IntervalStats timing = g_timing;
  const Counters n = g_counters;
  const float fps = g_fps;
  xSemaphoreGive(g_lock);

  const core::Power power = core::classifyPower(row.vcc);
  core::RtcTime now{};
  const auto pass = [](bool ok) { return ok ? "PASS" : "FAIL"; };
  char b[1600];
  int len = snprintf(
      b, sizeof(b),
      "WQ Caster board bring-up, built %s %s\n"
      "Running for %lu s, last reset: %s\n\n"
      "%s  Display        %s, ID 0x%02X, logo %.1f frames/s\n"
      "%s  PSRAM          %lu kB\n"
      "%s  SD card        %s, %llu MB, %.0f kB/s, slowest write %lu ms\n"
      "%s  IMU            address 0x%02X\n"
      "%s  Clock          %s before this start\n"
      "%s  Pressure       %s\n"
      "%s  Temperature    %s\n",
      __DATE__, __TIME__, millis() / 1000UL, resetReason(), pass(g_found.display),
      display::panelName(), display::panelId(), fps, pass(psramFound()),
      ESP.getPsramSize() / 1024UL, pass(g_found.sd), sdcard::mode(),
      g_found.sd ? sdcard::totalBytes() / 1000000ULL : 0ULL, g_found.sdSpeed,
      static_cast<unsigned long>(g_found.sdWorstMs), pass(g_found.imu), g_imu.address(),
      pass(g_found.clock && g_found.clockTicks),
      g_found.clockKeptTime ? "was running" : "was stopped",
      pass(probes::pressureType() != probes::Pressure::None), probes::pressureName(),
      pass(probes::temperatureType() != probes::Temperature::None), probes::temperatureName());
  String s(b);
  if (g_found.clock && g_clock.read(now)) {
    s += "      Clock value    " + String(static_cast<long long>(now.epoch)) + " s (Unix)\n";
  }
  s += "\nI2C on UART socket: " + hexList(g_found.probeBus);
  s += "\nI2C on main board:  " + hexList(g_found.mainBus);
  if (g_found.probesOnMainBus) s += "\nSensors are on the I2C socket, sharing the main board's bus.";
  len = snprintf(b, sizeof(b),
                 "\n\n5 Hz sampling: %lu rows, %.3f Hz, %lu missed, worst timing error %.1f ms\n"
                 "Failed reads: pressure %lu, temperature %lu, IMU %lu. Rows not saved: %lu\n\n"
                 "Pressure %.2f mbar, sensor temperature %.2f C\nTemperature %.4f C\n"
                 "Acceleration %.3f %.3f %.3f g\nRotation %.2f %.2f %.2f deg/s\n"
                 "Supply %.2f V, %s\n",
                 static_cast<unsigned long>(timing.count()), timing.rateHz(),
                 static_cast<unsigned long>(timing.missed()), timing.worstJitterUs() / 1000.0f,
                 static_cast<unsigned long>(n.pressureFails),
                 static_cast<unsigned long>(n.tempFails), static_cast<unsigned long>(n.imuFails),
                 static_cast<unsigned long>(n.queueFull), row.probe.pressureMbar,
                 row.probe.pressureTempC, row.probe.tempC, row.motion.accel[0],
                 row.motion.accel[1], row.motion.accel[2], row.motion.gyro[0], row.motion.gyro[1],
                 row.motion.gyro[2], row.vcc,
                 power.external ? "external power" : "battery");
  if (len > 0) s += b;
  return s;
}

void sampleTask(void*) {
  TickType_t wake = xTaskGetTickCount();
  float surfaceSum = 0;
  int surfaceCount = 0;
  for (;;) {
    Row row{};
    row.bootUs = esp_timer_get_time();
    row.motionOk = g_imu.read(row.motion);
    row.probe = probes::read();
    row.vcc = onboard::readVcc();

    xSemaphoreTake(g_lock, portMAX_DELAY);
    g_timing.tick(row.bootUs);
    if (isnan(row.probe.pressureMbar)) {
      ++g_counters.pressureFails;
    } else if (surfaceCount < 10) {
      surfaceSum += row.probe.pressureMbar;
      if (++surfaceCount == 10) g_surface = surfaceSum / 10;
    }
    if (isnan(row.probe.tempC)) ++g_counters.tempFails;
    if (!row.motionOk) ++g_counters.imuFails;
    g_latest = row;
    g_haveRow = true;
    if (g_sdLogging && xQueueSend(g_rows, &row, 0) != pdTRUE) ++g_counters.queueFull;
    xSemaphoreGive(g_lock);

    vTaskDelayUntil(&wake, pdMS_TO_TICKS(kPeriodMs));
  }
}

void centred(Arduino_Canvas& c, int y, uint8_t size, uint16_t colour, const char* text) {
  c.setTextSize(size);
  c.setTextColor(colour);
  c.setCursor((466 - static_cast<int>(strlen(text)) * 6 * size) / 2, y);
  c.print(text);
}

void drawChecks() {
  auto& c = display::canvas();
  c.fillScreen(RGB565_BLACK);
  centred(c, 50, 3, RGB565_WHITE, "BRING-UP");
  char sd[32], imu[32];
  snprintf(sd, sizeof(sd), "SD card %s", g_found.sd ? sdcard::mode() : "");
  snprintf(imu, sizeof(imu), "IMU 0x%02X", g_imu.address());
  const struct { bool ok; const char* name; } lines[] = {
      {g_found.display, display::panelName()},
      {g_found.sd, sd},
      {g_found.imu, imu},
      {g_found.clock && g_found.clockTicks, "Clock"},
      {probes::pressureType() != probes::Pressure::None, probes::pressureName()},
      {probes::temperatureType() != probes::Temperature::None, probes::temperatureName()}};
  const char* missing[] = {"", "", "", "", "Pressure sensor", "Temperature sensor"};
  int y = 105;
  for (int i = 0; i < 6; ++i, y += 42) {
    c.setTextSize(3);
    c.setCursor(75, y);
    c.setTextColor(lines[i].ok ? RGB565_GREEN : RGB565_RED);
    c.print(lines[i].ok ? "OK " : "NO ");
    c.setTextColor(RGB565_WHITE);
    c.setTextSize(!lines[i].ok && i >= 4 ? 2 : 3);
    c.print(!lines[i].ok && i >= 4 ? missing[i] : lines[i].name);
  }
  display::show();
}

void drawLive() {
  xSemaphoreTake(g_lock, portMAX_DELAY);
  const Row row = g_latest;
  const core::IntervalStats timing = g_timing;
  const float surface = g_surface;
  xSemaphoreGive(g_lock);
  auto& c = display::canvas();
  c.fillScreen(RGB565_BLACK);
  char b[40];
  const auto line = [&](int y, uint8_t size, uint16_t colour) { centred(c, y, size, colour, b); };
  if (isnan(row.probe.tempC)) snprintf(b, sizeof(b), "-- C");
  else snprintf(b, sizeof(b), "%.2f C", row.probe.tempC);
  line(80, 6, RGB565_WHITE);
  if (isnan(row.probe.pressureMbar) || isnan(surface)) snprintf(b, sizeof(b), "-- m");
  else snprintf(b, sizeof(b), "%.2f m", core::depthMetres(row.probe.pressureMbar, surface, core::kDensitySalt));
  line(150, 6, RGB565_WHITE);
  snprintf(b, sizeof(b), "%.1f mbar", row.probe.pressureMbar);
  line(220, 3, RGB565_LIGHTGREY);
  snprintf(b, sizeof(b), "%+.2f %+.2f %+.2f g", row.motion.accel[0], row.motion.accel[1], row.motion.accel[2]);
  line(262, 2, RGB565_LIGHTGREY);
  snprintf(b, sizeof(b), "%+.0f %+.0f %+.0f deg/s", row.motion.gyro[0], row.motion.gyro[1], row.motion.gyro[2]);
  line(290, 2, RGB565_LIGHTGREY);
  const core::Power p = core::classifyPower(row.vcc);
  if (p.external) snprintf(b, sizeof(b), "USB %.2f V", row.vcc);
  else snprintf(b, sizeof(b), "Battery %.2f V %d%%", row.vcc, p.percent);
  line(325, 2, RGB565_LIGHTGREY);
  snprintf(b, sizeof(b), "%.2f Hz, %lu missed", timing.rateHz(), static_cast<unsigned long>(timing.missed()));
  line(355, 2, RGB565_LIGHTGREY);
  display::show();
}

// Cycles checks, live readings and the logo, 8 s each. No touch needed.
void displayTask(void*) {
  for (;;) {
    drawChecks();
    vTaskDelay(pdMS_TO_TICKS(kScreenMs));
    for (uint32_t t = millis(); millis() - t < kScreenMs;) {
      drawLive();
      vTaskDelay(pdMS_TO_TICKS(kPeriodMs));
    }
    const uint32_t start = millis();
    uint32_t frames = 0;
    while (millis() - start < kScreenMs) {
      display::drawLogo((millis() - start) / 4000.0f * TWO_PI);
      display::show();
      ++frames;
      vTaskDelay(1);
    }
    xSemaphoreTake(g_lock, portMAX_DELAY);
    g_fps = frames * 1000.0f / (millis() - start);
    xSemaphoreGive(g_lock);
  }
}

String cell(float v, int digits) { return isnan(v) ? String() : String(v, digits); }

void writeRow(File& f, const Row& r) {
  String s = String(static_cast<long long>(r.bootUs / 1000)) + "," + cell(r.probe.pressureMbar, 2) +
             "," + cell(r.probe.tempC, 4) + "," + cell(r.probe.pressureTempC, 2);
  for (int i = 0; i < 3; ++i) s += "," + (r.motionOk ? String(r.motion.accel[i], 4) : String());
  for (int i = 0; i < 3; ++i) s += "," + (r.motionOk ? String(r.motion.gyro[i], 2) : String());
  s += "," + String(r.vcc, 3) + "\n";
  f.print(s);
}

File g_csv;
uint32_t g_rowsWritten = 0;

void saveReport(const String& text) {
  File f = sdcard::fs().open("/bringup/report.txt", FILE_WRITE);
  if (!f) return;
  f.print(text);
  f.close();
}

}  // namespace

void setup() {
  Serial.begin(115200);
  g_lock = xSemaphoreCreateMutex();
  g_rows = xQueueCreate(64, sizeof(Row));

  g_found.display = display::begin();
  if (g_found.display) {
    display::drawLogo(0);  // something to look at while the tests run
    display::show();
  }
  startBuses();
  g_found.imu = g_imu.begin(mainBus());
  checkClock();
  probes::begin();

  if (sdcard::begin()) {
    sdcard::fs().mkdir("/bringup");
    g_found.sd = sdcard::selfTest(g_found.sdSpeed, g_found.sdWorstMs);
    g_csv = sdcard::fs().open("/bringup/samples.csv", FILE_WRITE);
    if (g_csv) {
      g_csv.print("t_boot_ms,pressure_mbar,temp_c,ptemp_c,ax_g,ay_g,az_g,gx_dps,gy_dps,gz_dps,vcc_v\n");
      g_sdLogging = true;
    }
  }

  xTaskCreatePinnedToCore(sampleTask, "sample", 8192, nullptr, 10, nullptr, 1);
  if (g_found.display) xTaskCreatePinnedToCore(displayTask, "display", 8192, nullptr, 1, nullptr, 0);
}

void loop() {
  static uint32_t lastReport = 0;
  static uint32_t lastFlush = 0;
  Row row;
  while (g_sdLogging && xQueueReceive(g_rows, &row, 0) == pdTRUE) {
    writeRow(g_csv, row);
    if (++g_rowsWritten >= kMaxRows) {
      g_csv.close();
      g_sdLogging = false;
    }
  }
  const uint32_t now = millis();
  if (g_sdLogging && now - lastFlush > 1000) {
    lastFlush = now;
    g_csv.flush();
  }
  if (g_haveRow && (lastReport == 0 || now - lastReport > kReportEveryMs)) {
    lastReport = now;
    const String text = report();
    Serial.println(text);
    if (g_found.sd) saveReport(text);
  }
  delay(20);
}
