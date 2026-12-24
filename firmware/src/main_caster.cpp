// WQ Caster: shows live readings, detects casts and records them at 5 Hz. At the
// surface it runs a Wi-Fi network with a page and an API for data and settings.
//
// Sampling runs alone on core 1. Everything slow (SD card, screen, Wi-Fi) runs on
// core 0 and hears from it through a queue, so it can never delay a sample.
#include <Arduino.h>
#include <Preferences.h>
#include <esp_heap_caps.h>
#include <esp_mac.h>
#include <freertos/idf_additions.h>

#include <algorithm>
#include <atomic>
#include <memory>

#include "api.h"
#include "board/buses.h"
#include "board/carrier_clock.h"
#include "board/display.h"
#include "board/onboard.h"
#include "board/spinner.h"
#include "cast.h"
#include "files.h"
#include "net/net.h"
#include "screens.h"
#include "sensors/probes.h"
#include "storage/sdcard.h"
#include "store.h"

namespace {

constexpr char kFirmware[] = "0.4.0";
constexpr uint32_t kPeriodMs = 1000 / core::kSampleHz;
constexpr int kQueueLength = 400;  // over a minute, for a slow card or recovery
constexpr uint32_t kRetryMs = 10000;
constexpr uint32_t kDimAfterMs = 5 * 60 * 1000;
constexpr uint64_t kLowSpaceBytes = 500000000ULL;  // or a tenth of a small card

struct Message {
  enum Type : uint8_t { Start, Row, End } type;
  core::Record row;
  core::CastInfo* info;  // owned by the receiver, for Start and End
};

// What the screen shows. Guarded by g_lock.
struct Shared {
  core::Sample sample;
  float depth = NAN;
  core::CastState state = core::CastState::Boot;
  bool cardOk = false;
  bool recording = false;
  bool lowSpace = false;
  bool configProblem = false;
  int casts = 0;
  uint32_t endedAtMs = 0;  // when the last cast finished saving, or 0
  bool savedOk = false;
  float lastMaxDepth = 0;
  int64_t lastDurationMs = 0;
  uint64_t cardFree = 0, cardTotal = 0;
};

core::Config g_config;
Preferences g_flash;
onboard::Imu g_imu;
QueueHandle_t g_queue;
SemaphoreHandle_t g_lock;
Shared g_shared;
std::atomic<uint32_t> g_queueLost{0};
std::string g_device;
uint32_t g_boot = 0;
std::string g_bootToken;
bool g_configPending = false;    // guarded by g_lock
core::ClockState g_clock;        // guarded by g_lock
bool g_clockPending = false;     // guarded by g_lock
onboard::Clock g_rtc;
std::atomic<bool> g_rtcPending{false};   // set the clock chip from g_clock
std::atomic<bool> g_filesPending{true};  // casts may need times filled in
std::atomic<bool> g_casting{false};
// Guards the card and g_store. When both are needed, take it before g_lock.
SemaphoreHandle_t g_storeLock;
std::unique_ptr<core::CastStore> g_store;

struct Locked {
  Locked() { xSemaphoreTake(g_lock, portMAX_DELAY); }
  ~Locked() { xSemaphoreGive(g_lock); }
};

struct StoreLocked {
  StoreLocked() { xSemaphoreTake(g_storeLock, portMAX_DELAY); }
  ~StoreLocked() { xSemaphoreGive(g_storeLock); }
};

int64_t bootMs() { return esp_timer_get_time() / 1000; }

std::string nextCastId() {
  static uint32_t cast = 0;
  return core::makeCastId(g_device, g_boot, ++cast, static_cast<uint16_t>(esp_random()));
}

void post(const Message& m) {
  if (xQueueSend(g_queue, &m, 0) == pdTRUE) return;
  if (m.type == Message::Row) ++g_queueLost;
  else delete m.info;
}

struct QueueSink : core::CastSink {
  void onStart(const core::CastInfo& i) override { post({Message::Start, {}, new core::CastInfo(i)}); }
  void onRecord(const core::Record& r) override { post({Message::Row, r, nullptr}); }
  void onEnd(const core::CastInfo& i) override { post({Message::End, {}, new core::CastInfo(i)}); }
};

core::CastConfig castConfig() {
  core::CastConfig c = g_config.cast;
  // The BarXT resolves about 9 mm, so it needs a wider "steady" band.
  c.fallbackBandM = probes::pressureType() == probes::Pressure::KellerLD ? 0.03f : 0.01f;
  return c;
}

void useConfig(const core::Config& next, bool problem) {
  const std::string json = core::writeConfig(next);
  if (json != g_flash.getString("config", "").c_str()) g_flash.putString("config", json.c_str());
  Locked l;
  g_config = next;
  g_configPending = true;
  g_shared.configProblem = problem;
}

// Loads /config.json over the last good settings kept in flash.
void loadConfig(core::CastStore& store) {
  const std::string path = std::string(sdcard::mountPoint()) + "/config.json";
  std::string json;
  std::vector<std::string> problems;
  core::Config next = g_config;
  if (core::readFile(path, json) || core::readFile(path + ".tmp", json)) {
    core::parseConfig(json, next, problems);
    for (const auto& p : problems) store.logEvent(bootMs(), g_boot, "config: " + p);
    // Not after a problem, so that a mistake in the file can still be found and fixed.
    if (core::claimConfig(next, g_config, g_device) && problems.empty()) {
      core::replaceFile(path, core::writeConfig(next));
    }
  } else {
    next.device = g_device;
    core::replaceFile(path, core::writeConfig(next));
  }
  useConfig(next, !problems.empty());
}

void sampleTask(void*) {
  static QueueSink sink;
  core::CastInfo base;
  base.device = g_device;
  base.firmware = kFirmware;
  base.boot = g_boot;
  base.bootToken = g_bootToken;
  {
    Locked l;
    base.waterType = g_config.waterType;
    base.unitName = g_config.unitName;
    g_configPending = false;
  }
  base.pressureSensor = probes::pressureName();
  base.tempSensor = probes::temperatureName();
  auto session = std::make_unique<core::CastSession>(
      castConfig(), g_flash.getFloat("surface", NAN), base, nextCastId, sink);

  core::IntervalStats timing(kPeriodMs * 1000);
  uint32_t lastSearch = millis();
  TickType_t wake = xTaskGetTickCount();
  for (;;) {
    core::Sample s;
    const int64_t now = esp_timer_get_time();
    timing.tick(now);
    s.bootMs = now / 1000;
    s.motionOk = g_imu.read(s.motion);
    const probes::Reading p = probes::read();
    s.pressureMbar = p.pressureMbar;
    s.pressureTempC = p.pressureTempC;
    s.tempC = p.tempC;
    s.power = core::classifyPower(onboard::readVcc());
    s.missedTotal = timing.missed();
    {
      Locked l;
      if (g_clockPending) session->setTime(g_clock.offsetMs, g_clock.source);
      g_clockPending = false;
    }
    session->process(s);
    g_casting = session->detector().state() == core::CastState::Casting;

    // A sensor that was missing may have been plugged in.
    const bool idle = session->detector().state() != core::CastState::Casting;
    if (idle && millis() - lastSearch > kRetryMs) {
      lastSearch = millis();
      bool found = probes::pressureType() == probes::Pressure::None && probes::findPressure();
      found |= probes::temperatureType() == probes::Temperature::None && probes::findTemperature();
      if (found) {
        base.pressureSensor = probes::pressureName();
        base.tempSensor = probes::temperatureName();
        session->setSensors(base.pressureSensor, base.tempSensor);
        Locked l;
        g_configPending = true;
      }
    }
    {
      Locked l;
      g_shared.sample = s;
      g_shared.depth = session->detector().depth();
      g_shared.state = session->detector().state();
      if (g_configPending) {
        g_configPending = false;
        session->configure(castConfig(), g_config.waterType);
        session->setUnitName(g_config.unitName);
      }
    }
    vTaskDelayUntil(&wake, pdMS_TO_TICKS(kPeriodMs));
  }
}

// Everything below that uses g_store needs g_storeLock.
void countCard() {
  const int casts = g_store ? g_store->countCasts() : 0;
  const uint64_t total = g_store ? sdcard::totalBytes() : 0;
  const uint64_t free = g_store ? total - sdcard::usedBytes() : 0;
  Locked l;
  g_shared.casts = casts;
  g_shared.cardTotal = total;
  g_shared.cardFree = free;
  g_shared.lowSpace = g_store && free < std::min(kLowSpaceBytes, total / 10);
}

void openCard(bool mounted) {
  if (!mounted && !sdcard::begin()) return;
  g_store = std::make_unique<core::CastStore>(sdcard::mountPoint());
  if (!g_store->prepare()) {
    g_store.reset();
    return;
  }
  if (!mounted) loadConfig(*g_store);
  const std::string recovered = g_store->recover();
  if (!recovered.empty()) g_store->logEvent(bootMs(), g_boot, "recovered " + recovered);
  countCard();
  g_filesPending = true;
  Locked l;
  g_shared.cardOk = true;
}

void closeCard() {
  g_store.reset();
  countCard();
  Locked l;
  g_shared.cardOk = false;
}

void finishCast(core::CastInfo& info) {
  const bool saved = g_store && g_store->end(info);
  if (saved) {
    g_store->logEvent(bootMs(), g_boot, "saved " + info.id);
    core::ClockState clock;
    {
      Locked l;
      clock = g_clock;
    }
    // Synced in the moment between the cast starting and Wi-Fi turning off.
    if (clock.known && !info.utcKnown) {
      g_store->applyTime(g_bootToken, clock.offsetMs, clock.source, false);
      g_filesPending = true;
    }
    countCard();
  }
  {
    Locked l;
    g_shared.recording = false;
    g_shared.savedOk = saved;
    g_shared.endedAtMs = millis();
    g_shared.lastMaxDepth = info.maxDepthM;
    g_shared.lastDurationMs = info.endMs - info.startMs;
  }
  if (!saved) closeCard();  // mount it again
}

// Copies the synced time to the carrier board's clock and the display's own.
void setClockChips() {
  core::ClockState clock;
  {
    Locked l;
    clock = g_clock;
  }
  if (carrier::clock().state().found) {
    const bool ok = carrier::clock().set(clock.offsetMs);
    StoreLocked card;
    if (g_store) {
      g_store->logEvent(bootMs(), g_boot, ok ? "carrier clock set" : "carrier clock could not be set");
    }
  }
  constexpr int kFirstTickMs = 508;
  const int64_t second = (bootMs() + clock.offsetMs) / 1000 + 1;
  if (!g_rtc.setHeld(second)) return;
  const int64_t wait = (second + 1) * 1000 - kFirstTickMs - (bootMs() + clock.offsetMs);
  vTaskDelay(pdMS_TO_TICKS(max<int64_t>(0, wait)));
  g_rtc.release();
}

void writerTask(void*) {
  uint32_t lastTry = 0, lastFlush = 0;
  bool casting = false, recording = false;
  uint32_t lostBefore = 0;
  {
    StoreLocked card;
    if (g_shared.cardOk) openCard(true);
    if (g_store) {
      g_store->logEvent(bootMs(), g_boot, std::string("started ") + kFirmware + " after " +
                                              onboard::resetReason());
    }
  }
  for (;;) {
    Message m;
    const bool got = xQueueReceive(g_queue, &m, pdMS_TO_TICKS(100)) == pdTRUE;
    if (!got && !casting && !g_casting && g_rtcPending.exchange(false)) setClockChips();

    StoreLocked card;
    if (got) {
      if (m.type == Message::Start) {
        std::unique_ptr<core::CastInfo> info(m.info);
        casting = true;
        lostBefore = g_queueLost;
        recording = g_store && g_store->start(*info);
        if (info->zeroSource == core::ZeroSource::Measured) {
          g_flash.putFloat("surface", info->surfaceMbar);
        }
        Locked l;
        g_shared.recording = recording;
        g_shared.endedAtMs = 0;
      } else if (m.type == Message::Row) {
        if (g_store) g_store->append(m.row);
      } else {
        std::unique_ptr<core::CastInfo> info(m.info);
        info->lost += g_queueLost - lostBefore;
        casting = false;
        finishCast(*info);
      }
    }
    const uint32_t now = millis();
    if (casting && g_store && now - lastFlush >= 1000) {
      lastFlush = now;
      const bool ok = g_store->flush();
      if (ok != recording) {
        recording = ok;
        Locked l;
        g_shared.recording = ok;
      }
    }
    if (casting || g_casting) continue;
    if (now - lastTry > kRetryMs) {
      lastTry = now;
      // Reading a file shows whether the card is still there.
      std::string json;
      if (g_store && !core::readFile(std::string(sdcard::mountPoint()) + "/config.json", json)) {
        closeCard();
      }
      if (!g_store) openCard(false);
    }
    // One file per turn, so that waiting requests get the card in between.
    if (g_store && g_filesPending.exchange(false)) {
      if (g_store->fillNextCsv([] { return !g_casting; }) || g_casting) g_filesPending = true;
      else countCard();
    }
  }
}

std::string warningFor(const Shared& s) {
  if (probes::pressureType() == probes::Pressure::None || !std::isfinite(s.sample.pressureMbar)) {
    return "No depth sensor";
  }
  if (!s.cardOk) return "No SD card";
  if (probes::temperatureType() == probes::Temperature::None) return "No temp sensor";
  if (s.lowSpace) return "Card nearly full";
  if (s.configProblem) return "Check config file";
  if (!s.sample.motionOk) return "No motion sensor";
  if (!s.sample.power.external && s.sample.power.percent < 15) return "Battery low";
  return "";
}

std::string networkName() {  // call with g_lock held
  return g_config.ssid.empty() ? "WQ-Caster-" + g_device : g_config.ssid;
}

class Host : public core::ApiHost {
 public:
  core::DeviceStatus status() override {
    core::DeviceStatus s;
    Locked l;
    s.device = g_device;
    s.unitName = g_config.unitName;
    s.firmware = kFirmware;
    s.ssid = networkName();
    s.warning = warningFor(g_shared);
    s.pressureSensor = probes::pressureName();
    s.tempSensor = probes::temperatureName();
    s.state = g_shared.state;
    s.sample = g_shared.sample;
    s.depthM = g_shared.depth;
    s.cardFree = g_shared.cardFree;
    s.cardTotal = g_shared.cardTotal;
    s.bootMs = bootMs();
    return s;
  }
  core::ClockState clock() override {
    Locked l;
    return g_clock;
  }
  void setClock(const core::ClockState& c) override {
    {
      Locked l;
      g_clock = c;
      g_clockPending = true;
    }
    g_rtcPending = true;
    if (g_flash.getInt("tz", 0) != c.tzOffsetMin) g_flash.putInt("tz", c.tzOffsetMin);
  }
  std::string bootToken() override { return g_bootToken; }
  core::Config config() override {
    Locked l;
    return g_config;
  }
  bool saveConfig(const core::Config& wanted) override {
    core::Config c = wanted;
    c.device = g_device;
    StoreLocked card;
    if (!g_store || !core::replaceFile(std::string(sdcard::mountPoint()) + "/config.json",
                                       core::writeConfig(c))) {
      return false;
    }
    useConfig(c, false);
    return true;
  }
  core::CastStore* lockStore() override {
    xSemaphoreTake(g_storeLock, portMAX_DELAY);
    return g_store.get();
  }
  void unlockStore() override { xSemaphoreGive(g_storeLock); }
  void castsChanged() override { g_filesPending = true; }
};

std::string waterName(const std::string& type) {
  return type == "fresh" ? "Fresh" : type == "salt" ? "Salt" : "Custom";
}

void displayTask(void*) {
  uint32_t lastMotionMs = millis();
  float still[3] = {0, 0, 0};
  int level = -1, turned = -1;
  uint32_t castSeenMs = 0;
  bool logoShown = false;
  for (;;) {
    Shared s;
    std::string water;
    bool imperial;
    int brightness, rotation;
    core::ClockState clock;
    std::string ssid, unitName;
    {
      Locked l;
      s = g_shared;
      unitName = g_config.unitName;
      water = waterName(g_config.waterType);
      imperial = g_config.imperial;
      brightness = g_config.brightness;
      rotation = g_config.rotationDeg;
      clock = g_clock;
      ssid = networkName();
    }
    const uint32_t now = millis();

    // Dim when left alone. Handling the unit wakes it, since touch is sealed in.
    bool moved = false;
    for (int i = 0; i < 3; ++i) moved |= fabsf(s.sample.motion.accel[i] - still[i]) > 0.08f;
    if (moved || s.state == core::CastState::Casting || !s.sample.motionOk) {
      lastMotionMs = now;
      memcpy(still, s.sample.motion.accel, sizeof(still));
    }
    const int want = now - lastMotionMs > kDimAfterMs ? max(20, brightness / 4) : brightness;
    if (want != level) display::setBrightness(level = want);

    if (rotation != turned) display::setRotation(turned = rotation);

    if (s.state == core::CastState::Casting) {
      if (!castSeenMs) castSeenMs = now;
      // Opening the file takes a moment, so don't raise the alarm at once.
      const bool alert = !s.recording && now - castSeenMs > 3000;
      const float angle = (now % 4000) / 4000.0f * TWO_PI;
      if (logoShown && !alert) {
        spinner::draw(angle);
      } else {
        ui::drawCasting(display::framebuffer(), angle, alert ? "NOT RECORDING" : "", alert);
        display::show();
        logoShown = !alert;
      }
      vTaskDelay(1);
      continue;
    }
    castSeenMs = 0;
    logoShown = false;

    if (s.endedAtMs && now - s.endedAtMs < 4000) {
      char b[48];
      const long sec = static_cast<long>(s.lastDurationMs / 1000);
      snprintf(b, sizeof(b), "%.1f m, %ld min %02ld s", s.lastMaxDepth, sec / 60, sec % 60);
      ui::drawMessage(display::framebuffer(), s.savedOk ? "Cast saved" : "Cast not saved", b);
    } else {
      ui::SurfaceView v;
      v.tempC = s.sample.tempC;
      v.depthM = s.depth;
      v.imperial = imperial;
      v.uptimeS = bootMs() / 1000;
      if (clock.known) {
        const int64_t local = bootMs() + clock.offsetMs + clock.tzOffsetMin * 60000LL;
        v.time = core::isoTime(local).substr(11, 8);
      }
      if (net::up()) {
        v.ssid = ssid;
        v.address = net::kAddress;
      }
      v.name = unitName;
      v.water = water;
      v.battery = s.sample.power.external ? "External power"
                                          : std::to_string(s.sample.power.percent) + "% battery";
      v.casts = s.casts;
      v.warning = warningFor(s);
      const int minute = static_cast<int>(v.uptimeS / 60);
      v.shiftX = minute % 5 * 2 - 4;
      v.shiftY = minute / 5 % 5 * 2 - 4;
      ui::drawSurface(display::framebuffer(), v);
    }
    display::show();
    vTaskDelay(pdMS_TO_TICKS(kPeriodMs));
  }
}

// Uses a clock only if it has kept running since a sync. The carrier board's does
// so on its coin cell. The display's own needs its backup cell, or a restart
// without losing power.
void readClockChips() {
  const int tz = g_flash.getInt("tz", 0);
  const bool displayClock = g_rtc.begin(buses::onboard());
  int64_t offset;
  if (carrier::clock().readOffset(offset) && offset + bootMs() >= core::kEarliestUtcMs) {
    g_clock = {true, offset, "rtc", tz};
    g_clockPending = true;
    return;
  }
  core::RtcTime t;
  if (!displayClock || !g_rtc.read(t) || !t.valid ||
      t.epoch * 1000 < core::kEarliestUtcMs) {
    return;
  }
  const int64_t before = t.epoch;
  const uint32_t began = millis();
  while (t.epoch == before) {  // wait for it to tick over
    if (millis() - began > 1200) return;
    delay(5);
    if (!g_rtc.read(t) || !t.valid) return;
  }
  g_clock = {true, t.epoch * 1000 - bootMs(), "rtc", tz};
  g_clockPending = true;
}

}  // namespace

void setup() {
  Serial.begin(115200);
  g_lock = xSemaphoreCreateMutex();
  g_storeLock = xSemaphoreCreateMutex();
  g_queue = xQueueCreateWithCaps(kQueueLength, sizeof(Message), MALLOC_CAP_SPIRAM);

  uint8_t mac[6];
  esp_efuse_mac_get_default(mac);
  char device[8];
  snprintf(device, sizeof(device), "%02X%02X", mac[4], mac[5]);
  g_device = device;
  g_flash.begin("wqcaster");
  g_boot = g_flash.getUInt("boot", 0) + 1;
  g_flash.putUInt("boot", g_boot);

  char token[20];
  snprintf(token, sizeof(token), "%08lX%08lX", static_cast<unsigned long>(esp_random()),
           static_cast<unsigned long>(esp_random()));
  g_bootToken = token;

  std::vector<std::string> ignored;
  const String saved = g_flash.getString("config", "");
  if (!saved.isEmpty()) core::parseConfig(saved.c_str(), g_config, ignored);
  if (sdcard::begin()) {
    core::CastStore store(sdcard::mountPoint());
    if (store.prepare()) {
      loadConfig(store);
      g_shared.cardOk = true;
    }
  }

  const bool screen = display::begin(g_config.rotationDeg);
  if (screen) {
    ui::drawCasting(display::framebuffer(), 0, "", false);
    display::show();
  }
  buses::begin();
  g_imu.begin(buses::onboard());
  probes::begin(g_config.pressure);
  readClockChips();

  Serial.printf("WQ Caster %s, device %s, boot %lu. Screen %s, pressure %s, temperature %s, card %s\n",
                kFirmware, device, static_cast<unsigned long>(g_boot),
                screen ? display::panelName() : "failed", probes::pressureName(),
                probes::temperatureName(), g_shared.cardOk ? sdcard::mode() : "none");

  xTaskCreatePinnedToCore(sampleTask, "sample", 12288, nullptr, 10, nullptr, 1);
  xTaskCreatePinnedToCore(writerTask, "writer", 12288, nullptr, 5, nullptr, 0);
  static Host host;
  net::begin(host, [] { return !g_casting; });
  if (screen) xTaskCreatePinnedToCore(displayTask, "display", 8192, nullptr, 1, nullptr, 0);
}

void loop() { vTaskDelete(nullptr); }
