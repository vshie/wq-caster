// A pretend caster for the API tests and the computer web server.
#pragma once
#include <chrono>
#include <cstdlib>
#include <string>

#include "api.h"

struct FakeHost : core::ApiHost {
  std::string root;
  core::CastStore store;
  core::Config cfg;
  core::ClockState clk;
  bool card = true;
  int changes = 0;
  int64_t fixedMs = -1;
  core::CastState state = core::CastState::Surface;
  std::chrono::steady_clock::time_point began = std::chrono::steady_clock::now();

  static std::string temp() {
    char t[] = "/tmp/wqhostXXXXXX";
    return mkdtemp(t);
  }
  FakeHost() : root(temp()), store(root) { store.prepare(); }
  ~FakeHost() override { if (std::system(("rm -rf " + root).c_str())) {} }

  void addCast(uint32_t boot, int n, const std::string& token, int64_t startMs, float maxDepth) {
    core::CastInfo i;
    i.id = core::makeCastId("7F3A", boot, n, static_cast<uint16_t>(0xA000 + boot * 16 + n));
    i.device = "7F3A";
    i.unitName = cfg.unitName;
    i.boot = boot;
    i.bootToken = token;
    i.startMs = startMs;
    i.surfaceMbar = 1013.2f;
    i.waterType = "salt";
    store.start(i);
    const int rows = static_cast<int>(maxDepth * 4 * core::kSampleHz);
    for (int k = 0; k <= rows; ++k) {
      core::Record r;
      r.depthM = maxDepth * (1 - std::fabs(2.0f * k / rows - 1));
      r.s.bootMs = startMs + k * 200;
      r.s.pressureMbar = 1013.2f + r.depthM * 100.9f;
      // A warm layer over a thermocline. The sensor lags a little on the way up.
      const float d = r.depthM + (k > rows / 2 ? 0.35f : 0.0f);
      r.s.tempC = 11.2f + 6.8f / (1 + std::exp((d - 7.5f) / 1.1f)) - 0.03f * d + 0.02f * std::sin(k * 0.7f);
      r.s.power = core::classifyPower(3.92f);
      store.append(r);
    }
    i.rows = rows + 1;
    i.endMs = startMs + rows * 200;
    i.maxDepthM = maxDepth;
    i.state = "closed";
    i.endReason = core::EndReason::Surfaced;
    store.end(i);
  }

  int64_t bootMs() const {
    if (fixedMs >= 0) return fixedMs;
    return 1000000 + std::chrono::duration_cast<std::chrono::milliseconds>(
                         std::chrono::steady_clock::now() - began).count();
  }
  core::DeviceStatus status() override {
    core::DeviceStatus s;
    s.device = "7F3A";
    s.unitName = cfg.unitName;
    s.firmware = "0.3.0";
    s.ssid = cfg.ssid.empty() ? "WQ-Caster-7F3A" : cfg.ssid;
    s.pressureSensor = "Bar30";
    s.tempSensor = "Celsius R3";
    s.state = state;
    s.sample.tempC = 18.4262f;
    s.sample.pressureMbar = 1013.4f;
    s.sample.power = core::classifyPower(3.92f);
    s.depthM = 0.002f;
    s.bootMs = bootMs();
    if (card) { s.cardFree = 31200000000ULL; s.cardTotal = 31900000000ULL; }
    else s.warning = "No SD card";
    return s;
  }
  core::ClockState clock() override { return clk; }
  void setClock(const core::ClockState& c) override { clk = c; }
  std::string bootToken() override { return "now"; }
  core::Config config() override { return cfg; }
  bool saveConfig(const core::Config& c) override { cfg = c; return card; }
  core::CastStore* lockStore() override { return card ? &store : nullptr; }
  void unlockStore() override {}
  void castsChanged() override { ++changes; }
};
