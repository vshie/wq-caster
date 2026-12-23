// Config, CSV and metadata formats. Build: see README.md.
#include <algorithm>
#include <cstdio>

#include "files.h"

using namespace core;
static int failures = 0;
#define CHECK(cond) \
  do { if (!(cond)) { std::printf("FAIL line %d: %s\n", __LINE__, #cond); ++failures; } } while (0)

static void config() {
  Config c;
  std::vector<std::string> p;
  CHECK(parseConfig(R"({"water":{"type":"fresh"}})", c, p) && p.empty());
  CHECK(c.waterType == "fresh" && c.cast.density == 997);
  // A bad value keeps the last good one and is reported.
  CHECK(parseConfig(R"({"water":{"type":"soup"},"display":{"brightness":"x","rotation_deg":45}})", c, p));
  CHECK(p.size() == 3 && c.waterType == "fresh" && c.brightness == 200 && c.rotationDeg == 0);
  p.clear();
  CHECK(!parseConfig("{oops", c, p) && !parseConfig("[]", c, p) && c.waterType == "fresh");
  p.clear();
  CHECK(parseConfig(R"({"water":{"type":"custom"}})", c, p) && p.size() == 1 && c.waterType == "fresh");
  p.clear();
  CHECK(parseConfig(R"({"water":{"type":"custom","custom_density":1100}})", c, p) && p.empty());
  CHECK(c.cast.density == 1100);
  CHECK(parseConfig(R"({"cast":{"start_depth_m":0.1,"end_depth_m":0.2}})", c, p) && p.size() == 1);
  CHECK(c.cast.startDepthM == 0.15f && c.cast.endDepthM == 0.05f);

  // Unit name, setup and page theme.
  p.clear();
  CHECK(!c.setupDone && !c.lightTheme && c.unitName.empty());
  CHECK(parseConfig(R"({"unit":{"name":"Reef #1","setup_done":true},"page":{"theme":"light"}})", c, p) && p.empty());
  CHECK(c.unitName == "Reef #1" && c.setupDone && c.lightTheme);
  CHECK(parseConfig(R"({"unit":{"name":" x","setup_done":1},"page":{"theme":"pink"}})", c, p) && p.size() == 3);
  CHECK(parseConfig(R"({"unit":{"name":"1234567890123456789012345"}})", c, p) && p.size() == 4);
  CHECK(parseConfig(R"({"unit":{"name":5}})", c, p) && p.size() == 5 && c.unitName == "Reef #1");
  // A card from another caster does not rename this one, but a hand-written file can.
  Config own;
  own.unitName = "Boat";
  own.setupDone = true;
  Config other = c;
  other.device = "AAAA";
  other.ssid = "Theirs";
  own.ssid = "Ours";
  CHECK(claimConfig(other, own, "7F3A") && other.unitName == "Boat" && other.ssid == "Ours" && other.device == "7F3A");
  CHECK(!claimConfig(other, own, "7F3A"));
  other = c;
  other.device = "";
  CHECK(claimConfig(other, own, "7F3A") && other.unitName == "Reef #1" && other.device == "7F3A");

  c.ssid = "Bob's \"boat\"";
  c.imperial = true;
  c.pressure = PressureChoice::BarXT;
  Config d;
  p.clear();
  CHECK(parseConfig(writeConfig(c), d, p) && p.empty());
  CHECK(writeConfig(d) == writeConfig(c) && d.ssid == c.ssid && d.imperial && d.lightTheme);
  p.clear();
  CHECK(parseConfig(writeConfig(Config{}), d, p) && p.empty());
}

static void csv() {
  Record r;
  r.s.bootMs = 183400;
  r.s.pressureMbar = 1114.1f;
  r.depthM = 1.0f;
  r.s.tempC = 14.2578f;
  r.s.motionOk = true;
  r.s.motion.accel[2] = 0.998f;
  r.s.power = classifyPower(3.92f);
  CHECK(csvRow(r) ==
        ",183400,cast,1114.10,1.000,14.2578,,0.0000,0.0000,0.9980,0.00,0.00,0.00,3.92,68,0\n");
  CHECK(csvRow(r, true, 1798054182000 - 183400).rfind("2026-12-23T19:29:42.000Z,183400,", 0) == 0);
  r.s.power = classifyPower(4.7f);
  r.s.motionOk = false;
  r.pre = true;
  const std::string row = csvRow(r);
  CHECK(row == ",183400,pre,1114.10,1.000,14.2578,,,,,,,,,,1\n");
  CHECK(std::count(row.begin(), row.end(), ',') ==
        std::count(kCsvHeader, kCsvHeader + std::string(kCsvHeader).size(), ','));
  int64_t t; bool pre; float d;
  CHECK(parseCsvRow(row, t, pre, d) && t == 183400 && pre && d == 1.0f);
  CHECK(!parseCsvRow(row.substr(0, 20), t, pre, d) && !parseCsvRow(kCsvHeader, t, pre, d));
  CHECK(!parseCsvRow("", t, pre, d));
}

static void meta() {
  CastInfo i;
  i.id = makeCastId("7F3A", 42, 3, 0x9C1E);
  CHECK(i.id == "7F3A-0042-003-9C1E");
  i.device = "7F3A"; i.unitName = "Reef #1"; i.boot = 42; i.startMs = 183400; i.endMs = 9000000000; i.maxDepthM = 12.5f;
  i.surfaceMbar = 1013.2f; i.rows = 10; i.state = "closed"; i.zeroUncertain = true;
  i.zeroSource = ZeroSource::Saved; i.endReason = EndReason::Settled; i.waterType = "salt";
  CastInfo j;
  CHECK(parseMeta(writeMeta(i), j) && writeMeta(j) == writeMeta(i) && !j.utcKnown);
  i.utcKnown = true; i.utcOffsetMs = 1798053998600; i.timeSource = "browser";
  CHECK(writeMeta(i).find("\"start_utc\": \"2026-12-23T19:29:42.000Z\"") != std::string::npos);
  CHECK(parseMeta(writeMeta(i), j) && writeMeta(j) == writeMeta(i) && j.utcKnown);
  CHECK(!parseMeta("{}", j) && !parseMeta("", j));
}

int main() {
  config(); csv(); meta();
  CHECK(isoTime(1835395200000) == "2028-02-29T00:00:00.000Z" && isoTime(0) == "1970-01-01T00:00:00.000Z");
  std::printf(failures ? "%d checks failed\n" : "All file checks passed\n", failures);
  return failures != 0;
}
