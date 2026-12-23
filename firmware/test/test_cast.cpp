// Simulated casts. Build: see README.md.
#include <cstdio>
#include <functional>
#include <random>
#include <vector>

#include "cast.h"

using namespace core;
static int failures = 0;
#define CHECK(cond) \
  do { if (!(cond)) { std::printf("FAIL line %d: %s\n", __LINE__, #cond); ++failures; } } while (0)

struct Capture : CastSink {
  std::vector<CastInfo> starts, ends;
  std::vector<std::vector<Record>> rows;
  void onStart(const CastInfo& i) override { starts.push_back(i); rows.emplace_back(); }
  void onRecord(const Record& r) override { rows.back().push_back(r); }
  void onEnd(const CastInfo& i) override { ends.push_back(i); }
};

static int g_id = 0;
static std::string nextId() { return "id" + std::to_string(++g_id); }

struct Sim {
  CastConfig cfg;
  Capture out;
  CastSession session;
  std::mt19937 rng{1};
  float noise = 0.2f, step = 0;
  int64_t t = 1000;
  Sim(CastConfig c = {}, float saved = NAN) : cfg(c), session(c, saved, CastInfo{}, nextId, out) {}
  // Runs `seconds`; `truth` gives absolute pressure in mbar from elapsed seconds.
  void run(float seconds, const std::function<float(float)>& truth) {
    std::normal_distribution<float> n(0, noise);
    for (int i = 0; i < seconds * kSampleHz; ++i, t += 200) {
      Sample s;
      s.bootMs = t;
      s.pressureMbar = truth(i / float(kSampleHz)) + n(rng);
      if (step > 0) s.pressureMbar = std::round(s.pressureMbar / step) * step;
      session.process(s);
    }
  }
  float mbar(float depth) const { return depth * cfg.density * 9.80665f / 100; }
};

// Down to `max` metres and back at `speed` m/s, from air pressure `air`.
static void profile(Sim& s, float air, float max, float speed, float driftMbar = 0) {
  const float leg = max / speed;
  s.run(2 * leg, [&](float x) {
    const float d = x < leg ? x * speed : (2 * leg - x) * speed;
    return air + s.mbar(d) + driftMbar * x / (2 * leg);
  });
}
static std::function<float(float)> still(float p) { return [p](float) { return p; }; }

static void normalCast() {
  Sim s;
  s.run(60, still(1008));
  profile(s, 1008, 20, 0.5f);
  s.run(60, still(1008));
  CHECK(s.out.starts.size() == 1 && s.out.ends.size() == 1);
  const CastInfo& i = s.out.ends.at(0);
  CHECK(i.endReason == EndReason::Surfaced && !i.zeroUncertain && !i.shortCast());
  CHECK(std::fabs(i.maxDepthM - 20) < 0.1f && std::fabs(i.surfaceMbar - 1008) < 0.5f);
  const auto& r = s.out.rows.at(0);
  CHECK(i.rows == r.size());
  CHECK(r.front().pre && s.out.starts[0].startMs - r.front().s.bootMs >= 4000);
  for (size_t k = 1; k < r.size(); ++k) CHECK(r[k].s.bootMs - r[k - 1].s.bootMs == 200);
  for (const auto& x : r) CHECK(x.pre == (x.s.bootMs < i.startMs));
  for (const auto& x : r)
    if (x.s.bootMs == i.startMs) CHECK(x.depthM > 0.15f && x.depthM < 0.5f);
}

static void repeatedCasts() {
  Sim s;
  s.run(30, still(1013));
  for (int k = 0; k < 5; ++k) { profile(s, 1013, 5, 1); s.run(20, still(1013)); }
  CHECK(s.out.ends.size() == 5);
  CHECK(s.out.ends[0].id != s.out.ends[1].id);
}

static void slowDescent(float speed) {
  Sim s;  // must not be absorbed by surface tracking
  s.run(120, still(1013));
  profile(s, 1013, 2, speed);
  s.run(60, still(1013));
  CHECK(s.out.ends.size() == 1);
  CHECK(std::fabs(s.out.ends.at(0).maxDepthM - 2) < 0.05f);
}

static void weather() {
  Sim s;  // a deep low passing over six hours, with no cast
  s.run(6 * 3600, [](float x) { return 1015 - 30 * std::sin(x / (6 * 3600) * 3.14159f); });
  CHECK(s.out.starts.empty());
  CHECK(std::fabs(s.session.detector().depth()) < 0.02f);
}

static void waves() {
  Sim s;
  s.run(30, still(1013));
  profile(s, 1013, 10, 0.5f);
  // Two minutes bobbing between the surface and 0.4 m, then lifted out.
  s.run(120, [&](float x) { return 1013 + s.mbar(0.2f - 0.2f * std::cos(x * 1.5f)); });
  CHECK(s.out.ends.empty());
  s.run(15, still(1013));
  CHECK(s.out.ends.size() == 1 && s.out.starts.size() == 1);
}

static void drift(float mbar) {
  Sim s;  // the sensor's zero moves during the cast
  s.run(30, still(1013));
  profile(s, 1013, 50, 1, mbar);
  s.run(300, still(1013 + mbar));
  CHECK(s.out.starts.size() == 1 && s.out.ends.size() == 1);
  CHECK(std::fabs(s.session.detector().depth()) < 0.05f);
  profile(s, 1013 + mbar, 5, 0.5f);  // the next cast must still be right
  s.run(60, still(1013 + mbar));
  CHECK(s.out.ends.size() == 2);
  CHECK(std::fabs(s.out.ends.back().maxDepthM - 5) < 0.1f);
}

static void bootUnderwater(float saved, ZeroSource expect) {
  Sim s({}, saved);
  s.run(20, [&](float) { return 1005 + s.mbar(8); });
  CHECK(s.out.starts.size() == 1);
  CHECK(s.out.starts.at(0).zeroSource == expect && s.out.starts[0].zeroUncertain);
  CHECK(!s.out.rows[0].front().pre);
  s.run(10, [&](float x) { return 1005 + s.mbar(8 - 0.8f * x); });
  s.run(60, still(1005));
  CHECK(s.out.ends.size() == 1);
}

static void bootAtAltitude() {
  Sim s({}, 1013);
  s.run(30, still(800));
  profile(s, 800, 5, 0.5f);
  s.run(30, still(800));
  CHECK(s.out.ends.size() == 1 && s.out.ends[0].zeroUncertain);
  CHECK(std::fabs(s.out.ends[0].maxDepthM - 5) < 0.1f);
}

static void heldShallow() {
  Sim s;  // parked still at 0.2 m, lifted out, then cast again
  s.run(30, still(1013));
  profile(s, 1013, 5, 0.5f);
  s.run(60, [&](float) { return 1013 + s.mbar(0.2f); });
  CHECK(s.out.ends.size() == 1 && s.out.ends[0].endReason == EndReason::Settled);
  s.run(20, still(1013));
  CHECK(std::fabs(s.session.detector().surface() - 1013) < 1);
  profile(s, 1013, 5, 0.5f);
  s.run(30, still(1013));
  CHECK(s.out.ends.size() == 2 && s.out.ends[1].zeroUncertain);
  CHECK(std::fabs(s.out.ends[1].maxDepthM - 5) < 0.1f);
}

static void sensorLoss() {
  Sim s;
  s.run(30, still(1013));
  s.run(10, [&](float x) { return 1013 + s.mbar(x); });
  s.run(5, still(NAN));  // brief dropout keeps the cast going
  s.run(10, [&](float) { return 1013 + s.mbar(10); });
  CHECK(s.out.ends.empty());
  s.run(70, still(NAN));
  CHECK(s.out.ends.size() == 1 && s.out.ends[0].endReason == EndReason::SensorLost);
  CHECK(s.out.starts.size() == 1);
}

static void barXt() {
  CastConfig c;
  c.fallbackBandM = 0.03f;
  Sim s(c);
  s.noise = 0.5f;
  s.step = 0.92f;
  s.run(120, still(1013));
  CHECK(s.out.starts.empty());
  profile(s, 1013, 30, 1, 12);
  s.run(120, still(1025));
  CHECK(s.out.starts.size() == 1 && s.out.ends.size() == 1);
}

static void configDuringCast() {
  Sim s;
  s.run(30, still(1013));
  s.run(10, [&](float x) { return 1013 + s.mbar(x); });
  CastConfig fresh;
  fresh.density = kDensityFresh;
  s.session.configure(fresh, "fresh");
  s.run(10, [&](float x) { return 1013 + s.mbar(10 - x); });
  s.run(20, still(1013));
  CHECK(s.out.ends.at(0).density == kDensitySalt);
  profile(s, 1013, 5, 1);
  s.run(20, still(1013));
  CHECK(s.out.ends.at(1).density == kDensityFresh && s.out.ends[1].waterType == "fresh");
}

int main() {
  normalCast(); repeatedCasts(); slowDescent(0.01f); slowDescent(0.003f); weather(); waves();
  for (float d : {-25.f, -8.f, 4.f, 10.f, 20.f}) drift(d);
  bootUnderwater(1006, ZeroSource::Saved);
  bootUnderwater(NAN, ZeroSource::Standard);
  bootAtAltitude(); heldShallow(); sensorLoss(); barXt(); configDuringCast();
  std::printf(failures ? "%d checks failed\n" : "All cast checks passed\n", failures);
  return failures != 0;
}
