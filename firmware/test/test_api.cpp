// The HTTP API against a pretend caster. Build: see README.md.
#include <ArduinoJson.h>

#include <cstdio>
#include <fstream>

#include "fake_host.h"

using namespace core;
static int failures = 0;
#define CHECK(cond) \
  do { if (!(cond)) { std::printf("FAIL line %d: %s\n", __LINE__, #cond); ++failures; } } while (0)

static ApiResponse call(FakeHost& h, const char* method, const std::string& path,
                        const std::string& body = "", const char* type = "application/json") {
  const size_t q = path.find('?');
  return handleApi(h, {method, "/api/v1" + path.substr(0, q),
                       q == std::string::npos ? "" : path.substr(q + 1), type, body});
}
static JsonDocument parsed(const ApiResponse& r) {
  JsonDocument d;
  CHECK(!deserializeJson(d, r.body));
  return d;
}

static void timeAndCasts() {
  FakeHost h;
  h.fixedMs = 1000000;
  h.addCast(1, 1, "old", 5000, 3);
  h.addCast(2, 1, "now", 600000, 5);
  h.addCast(2, 2, "now", 800000, 8);

  JsonDocument s = parsed(call(h, "GET", "/status"));
  CHECK(s["state"] == "surface" && s["time"]["synced"] == false && s["warning"].isNull());
  CHECK(s["battery"]["percent"] == 68 && std::fabs(s["depth_m"].as<double>() - 0.002) < 1e-6);

  JsonDocument l = parsed(call(h, "GET", "/casts"));
  CHECK(l["casts"].size() == 3);
  const std::string newest = l["casts"][0]["cast_id"], middle = l["casts"][1]["cast_id"],
                    oldest = l["casts"][2]["cast_id"];
  CHECK(l["casts"][0]["filename"] == "unsynced_t000800s_" + newest + ".csv");
  CHECK(parsed(call(h, "GET", "/casts?since=" + middle))["casts"].size() == 1);
  CHECK(parsed(call(h, "GET", "/casts?since=" + newest))["casts"].size() == 0);
  CHECK(call(h, "GET", "/casts?since=../x").status == 400);

  // Bad clocks are refused and change nothing.
  for (const char* bad : {"{}", "nope", R"({"utc_ms":"1798054182000"})", R"({"utc_ms":0})",
                          R"({"utc_ms":946684800000})", R"({"utc_ms":9998054182000})",
                          R"({"utc_ms":1798054182000,"tz_offset_min":9999})"})
    CHECK(call(h, "POST", "/time", bad).status == 400);
  CHECK(!h.clk.known);
  CHECK(call(h, "POST", "/time", R"({"utc_ms":1798054182000})", "text/plain").status == 415);

  const auto t = parsed(call(h, "POST", "/time",
                             R"({"utc_ms":1798054182000,"tz_offset_min":-480,"source":"browser"})"));
  CHECK(t["casts_corrected"] == 2 && t["casts_still_unknown"] == 1 && h.changes == 1);
  CHECK(h.clk.offsetMs == 1798053182000 && h.clk.tzOffsetMin == -480);
  CHECK(parsed(call(h, "GET", "/status"))["time"]["utc_ms"] == 1798054182000);

  const JsonDocument c = parsed(call(h, "GET", "/casts/" + newest));
  CHECK(c["start_utc"] == "2026-12-23T19:26:22.000Z");
  CHECK(c["filename"] == "20261223T192622Z_" + newest + ".csv");
  // Asking for the data finishes filling in the times first.
  const ApiResponse d = call(h, "GET", "/casts/" + newest + "/data.csv");
  CHECK(d.status == 200 && d.downloadName == c["filename"]);
  std::ifstream f(d.filePath);
  std::string line;
  std::getline(f, line);
  std::getline(f, line);
  CHECK(line.rfind("2026-12-23T19:26:22.000Z,800000,cast,", 0) == 0);
  CHECK(parsed(call(h, "GET", "/casts/" + oldest))["start_utc"].isNull());

  CHECK(call(h, "DELETE", "/casts/" + middle).status == 200);
  CHECK(call(h, "DELETE", "/casts/" + middle).status == 404);
  CHECK(parsed(call(h, "GET", "/casts"))["casts"].size() == 2);
}

static void preparingDuringCast() {
  FakeHost h;
  h.fixedMs = 1000000;
  h.addCast(2, 1, "now", 600000, 5);
  call(h, "POST", "/time", R"({"utc_ms":1798054182000})");
  h.state = CastState::Casting;
  const std::string id = h.store.list().at(0).id;
  CHECK(call(h, "GET", "/casts/" + id + "/data.csv").status == 503);
  h.state = CastState::Surface;
  CHECK(call(h, "GET", "/casts/" + id + "/data.csv").status == 200);
}

static void config() {
  FakeHost h;
  CHECK(parsed(call(h, "GET", "/config"))["water"]["type"] == "salt");
  CHECK(call(h, "PUT", "/config", R"({"water":{"type":"fresh"}})").status == 200);
  CHECK(h.cfg.waterType == "fresh");
  const auto bad = call(h, "PUT", "/config", R"({"water":{"type":"salt"},"display":{"brightness":9}})");
  CHECK(bad.status == 400 && h.cfg.waterType == "fresh");
  CHECK(parsed(bad)["message"] == "display.brightness is not valid");
}

static void unitName() {
  FakeHost h;
  h.fixedMs = 1000000;
  const char* body = R"({"unit":{"name":"Reef #1, east","setup_done":true},"page":{"theme":"light"}})";
  const JsonDocument c = parsed(call(h, "PUT", "/config", body));
  CHECK(c["unit"]["name"] == "Reef #1, east" && c["unit"]["setup_done"] == true && c["page"]["theme"] == "light");
  CHECK(parsed(call(h, "GET", "/info"))["unit_name"] == "Reef #1, east");
  CHECK(parsed(call(h, "GET", "/status"))["unit_name"] == "Reef #1, east");
  h.addCast(2, 1, "now", 600000, 5);
  const JsonDocument l = parsed(call(h, "GET", "/casts"));
  const std::string id = l["casts"][0]["cast_id"];
  CHECK(l["casts"][0]["unit_name"] == "Reef #1, east");
  CHECK(l["casts"][0]["filename"] == "unsynced_t000600s_Reef-1-east_" + id + ".csv");
}

static void badRequests() {
  FakeHost h;
  CHECK(call(h, "GET", "/nothing").status == 404);
  CHECK(call(h, "DELETE", "/config").status == 405);
  CHECK(call(h, "GET", "/casts/..%2f..%2fconfig.json").status == 404);
  CHECK(call(h, "GET", "/casts/../../config.json").status == 404);
  CHECK(call(h, "GET", "/casts/7F3A-0001-001-0000").status == 404);
  h.card = false;
  CHECK(call(h, "GET", "/casts").status == 503);
  CHECK(call(h, "GET", "/status").status == 200);
  CHECK(call(h, "POST", "/time", R"({"utc_ms":1798054182000})").status == 200 && h.clk.known);
}

static void ranges() {
  int64_t a, b;
  bool ok;
  CHECK(!parseRange("", 100, a, b, ok) && !parseRange("bytes=0-1,5-6", 100, a, b, ok));
  CHECK(!parseRange("bytes=x-", 100, a, b, ok) && !parseRange("bytes=9-3", 100, a, b, ok));
  CHECK(parseRange("bytes=0-", 100, a, b, ok) && ok && a == 0 && b == 99);
  CHECK(parseRange("bytes=10-19", 100, a, b, ok) && ok && a == 10 && b == 19);
  CHECK(parseRange("bytes=90-500", 100, a, b, ok) && ok && b == 99);
  CHECK(parseRange("bytes=-10", 100, a, b, ok) && ok && a == 90 && b == 99);
  CHECK(parseRange("bytes=100-", 100, a, b, ok) && !ok);
}

int main() {
  timeAndCasts(); preparingDuringCast(); config(); unitName(); badRequests(); ranges();
  std::printf(failures ? "%d checks failed\n" : "All API checks passed\n", failures);
  return failures != 0;
}
