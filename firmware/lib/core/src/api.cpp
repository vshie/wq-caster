#include "api.h"

#include <ArduinoJson.h>

#include <cstdlib>

namespace core {
namespace {

class StoreLock {
 public:
  explicit StoreLock(ApiHost& h) : host_(h), store_(h.lockStore()) {}
  ~StoreLock() { host_.unlockStore(); }
  StoreLock(const StoreLock&) = delete;
  CastStore* operator->() const { return store_; }
  explicit operator bool() const { return store_ != nullptr; }

 private:
  ApiHost& host_;
  CastStore* store_;
};

ApiResponse json(JsonDocument& doc, int status = 200) {
  ApiResponse r;
  r.status = status;
  serializeJson(doc, r.body);
  return r;
}

ApiResponse error(int status, const char* code, const std::string& message) {
  JsonDocument doc;
  doc["error"] = code;
  doc["message"] = message;
  return json(doc, status);
}

void put(JsonVariant v, float value, int digits) {
  if (std::isfinite(value)) {
    const double scale = std::pow(10.0, digits);
    v.set(std::round(value * scale) / scale);
  } else {
    v.set(nullptr);
  }
}

const char* stateName(CastState s) {
  return s == CastState::Casting ? "casting" : s == CastState::Surface ? "surface" : "starting";
}

ApiResponse getInfo(ApiHost& host) {
  const DeviceStatus s = host.status();
  JsonDocument doc;
  doc["product"] = "WQ Caster";
  doc["api"] = 1;
  doc["device"] = s.device;
  doc["unit_name"] = s.unitName;
  doc["firmware"] = s.firmware;
  doc["boot_ms"] = s.bootMs;
  return json(doc);
}

ApiResponse getStatus(ApiHost& host) {
  const DeviceStatus s = host.status();
  const ClockState c = host.clock();
  JsonDocument doc;
  doc["device"] = s.device;
  doc["unit_name"] = s.unitName;
  doc["firmware"] = s.firmware;
  doc["state"] = stateName(s.state);
  put(doc["temp_c"].to<JsonVariant>(), s.sample.tempC, 4);
  put(doc["depth_m"].to<JsonVariant>(), s.depthM, 3);
  put(doc["pressure_mbar"].to<JsonVariant>(), s.sample.pressureMbar, 2);
  doc["pressure_sensor"] = s.pressureSensor;
  doc["temperature_sensor"] = s.tempSensor;
  JsonObject battery = doc["battery"].to<JsonObject>();
  battery["external_power"] = s.sample.power.external;
  if (s.sample.power.external) {
    battery["volts"] = nullptr;
    battery["percent"] = nullptr;
  } else {
    put(battery["volts"].to<JsonVariant>(), s.sample.power.volts, 2);
    battery["percent"] = s.sample.power.percent;
  }
  JsonObject time = doc["time"].to<JsonObject>();
  time["synced"] = c.known;
  time["boot_ms"] = s.bootMs;
  if (c.known) {
    time["utc_ms"] = s.bootMs + c.offsetMs;
    time["source"] = c.source;
    time["tz_offset_min"] = c.tzOffsetMin;
  }
  JsonObject card = doc["card"].to<JsonObject>();
  card["ok"] = s.cardTotal > 0;
  card["free_mb"] = s.cardFree / 1000000;
  card["total_mb"] = s.cardTotal / 1000000;
  doc["ssid"] = s.ssid;
  if (s.warning.empty()) doc["warning"] = nullptr;
  else doc["warning"] = s.warning;
  return json(doc);
}

ApiResponse postTime(ApiHost& host, const std::string& body) {
  // Read first: parsing takes time that would otherwise go into the offset.
  const int64_t now = host.status().bootMs;
  JsonDocument in;
  if (deserializeJson(in, body) || !in["utc_ms"].is<int64_t>()) {
    return error(400, "bad_request", "utc_ms is required");
  }
  const int64_t utc = in["utc_ms"];
  if (utc < kEarliestUtcMs || utc > 4102444800000) {  // 2100
    return error(400, "bad_time", "That time is not plausible. Check the clock on the sending device");
  }
  const int tz = in["tz_offset_min"] | 0;
  if (tz < -14 * 60 || tz > 14 * 60) return error(400, "bad_time", "tz_offset_min is not valid");
  ClockState c;
  c.known = true;
  c.offsetMs = utc - now;
  c.source = in["source"] | "client";
  if (c.source.size() > 24) c.source.resize(24);
  c.tzOffsetMin = tz;
  host.setClock(c);

  CastStore::TimeResult result;
  {
    StoreLock store(host);
    if (store) {
      result = store->applyTime(host.bootToken(), c.offsetMs, c.source, in["reapply"] | false);
    }
  }
  if (result.corrected) host.castsChanged();
  JsonDocument doc;
  doc["ok"] = true;
  doc["casts_corrected"] = result.corrected;
  doc["casts_still_unknown"] = result.unknown;
  return json(doc);
}

ApiResponse putConfig(ApiHost& host, const std::string& body) {
  Config c = host.config();
  std::vector<std::string> problems;
  if (!parseConfig(body, c, problems) || !problems.empty()) {
    std::string all;
    for (const auto& p : problems) all += (all.empty() ? "" : "; ") + p;
    return error(400, "bad_config", all);
  }
  if (!host.saveConfig(c)) return error(507, "not_saved", "The SD card could not be written");
  ApiResponse r;
  r.body = writeConfig(c);
  return r;
}

void describe(JsonObject o, const CastInfo& c) {
  JsonDocument meta;
  deserializeJson(meta, writeMeta(c));
  o.set(meta.as<JsonObject>());
  o["filename"] = downloadName(c);
}

ApiResponse listCasts(ApiHost& host, const std::string& query) {
  std::string since;
  const std::string key = "since=";
  const size_t at = query.find(key);
  if (at == 0 || (at != std::string::npos && query[at - 1] == '&')) {
    since = query.substr(at + key.size(), query.find('&', at) - at - key.size());
    if (!validCastId(since)) return error(400, "bad_request", "since must be a cast ID");
  }
  StoreLock store(host);
  if (!store) return error(503, "no_card", "No SD card");
  JsonDocument doc;
  JsonArray casts = doc["casts"].to<JsonArray>();
  for (const CastInfo& c : store->list()) {
    if (c.id == since) break;
    if (c.state != "open") describe(casts.add<JsonObject>(), c);
  }
  return json(doc);
}

ApiResponse castRequest(ApiHost& host, const std::string& method, const std::string& rest) {
  const size_t slash = rest.find('/');
  const std::string id = rest.substr(0, slash);
  const std::string sub = slash == std::string::npos ? "" : rest.substr(slash + 1);
  if (!validCastId(id)) return error(404, "not_found", "No such cast");

  const bool data = sub == "data.csv";
  if (!sub.empty() && !data) return error(404, "not_found", "No such page");
  if (method != "GET" && (data || method != "DELETE")) {
    return error(405, "bad_method", "Not supported here");
  }
  bool changed = false;
  ApiResponse r;
  {
    StoreLock store(host);
    if (!store) return error(503, "no_card", "No SD card");
    CastInfo c;
    if (!store->load(id, c) || c.state == "open") return error(404, "not_found", "No such cast");
    if (method == "DELETE") {
      if (!store->remove(id)) return error(500, "not_deleted", "The cast could not be deleted");
      changed = true;
      JsonDocument doc;
      doc["ok"] = true;
      r = json(doc);
    } else if (data) {
      // Usually done in the background already.
      if (c.utcKnown && !c.csvHasUtc) {
        if (!store->fillCsv(c, [&] { return host.status().state != CastState::Casting; })) {
          if (host.status().state == CastState::Casting) {
            return error(503, "casting", "A cast has started. Try again when it is over");
          }
          return error(500, "not_ready", "The times could not be added to this file. The card may be full");
        }
      }
      r.filePath = store->dataPath(id);
      r.downloadName = downloadName(c);
    } else {
      JsonDocument doc;
      describe(doc.to<JsonObject>(), c);
      r = json(doc);
    }
  }
  if (changed) host.castsChanged();
  return r;
}

}  // namespace

bool validCastId(const std::string& id) {
  if (id.empty() || id.size() > 40) return false;
  for (char ch : id)
    if (!((ch >= '0' && ch <= '9') || (ch >= 'A' && ch <= 'F') || ch == '-')) return false;
  return true;
}

std::string downloadName(const CastInfo& c) {
  std::string unit;
  for (char ch : c.unitName) {
    const bool plain = (ch >= '0' && ch <= '9') || (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z');
    if (plain) unit += ch;
    else if (!unit.empty() && unit.back() != '-') unit += '-';
  }
  while (!unit.empty() && unit.back() == '-') unit.pop_back();
  if (!unit.empty()) unit += '_';
  if (c.utcKnown) {
    std::string t;
    for (char ch : isoTime(c.startMs + c.utcOffsetMs).substr(0, 19))
      if (ch != '-' && ch != ':') t += ch;
    return t + "Z_" + unit + c.id + ".csv";
  }
  char b[32];
  std::snprintf(b, sizeof(b), "unsynced_t%06ds_", static_cast<int>(c.startMs / 1000));
  return b + unit + c.id + ".csv";
}

bool parseRange(const std::string& header, int64_t size, int64_t& first, int64_t& last,
                bool& satisfiable) {
  satisfiable = true;
  if (header.rfind("bytes=", 0) != 0 || header.find(',') != std::string::npos) return false;
  const std::string spec = header.substr(6);
  const size_t dash = spec.find('-');
  if (dash == std::string::npos) return false;
  const std::string a = spec.substr(0, dash), b = spec.substr(dash + 1);
  for (const std::string* s : {&a, &b})
    if (s->size() > 15 || s->find_first_not_of("0123456789") != std::string::npos) return false;
  if (a.empty() && b.empty()) return false;
  if (a.empty()) {
    const int64_t n = std::strtoll(b.c_str(), nullptr, 10);
    first = n >= size ? 0 : size - n;
    last = size - 1;
    satisfiable = n > 0 && size > 0;
    return true;
  }
  first = std::strtoll(a.c_str(), nullptr, 10);
  last = b.empty() ? size - 1 : std::strtoll(b.c_str(), nullptr, 10);
  if (last < first && !b.empty()) return false;
  if (last >= size) last = size - 1;
  satisfiable = first < size;
  return true;
}

ApiResponse handleApi(ApiHost& host, const ApiRequest& q) {
  const std::string base = "/api/v1";
  if (q.path.rfind(base + "/", 0) != 0) return error(404, "not_found", "No such page");
  const std::string path = q.path.substr(base.size());

  // Browsers must ask permission before another site can send JSON, and none is
  // given. This stops a web page elsewhere from changing the caster.
  if ((q.method == "POST" || q.method == "PUT") &&
      q.contentType.rfind("application/json", 0) != 0) {
    return error(415, "bad_type", "Send application/json");
  }

  const auto only = [&](const char* m) { return q.method == m; };
  if (path == "/info" && only("GET")) return getInfo(host);
  if (path == "/status" && only("GET")) return getStatus(host);
  if (path == "/time" && only("POST")) return postTime(host, q.body);
  if (path == "/config" && only("PUT")) return putConfig(host, q.body);
  if (path == "/config" && only("GET")) {
    ApiResponse r;
    r.body = writeConfig(host.config());
    return r;
  }
  if (path == "/casts" && only("GET")) return listCasts(host, q.query);
  if (path.rfind("/casts/", 0) == 0) return castRequest(host, q.method, path.substr(7));
  for (const char* known : {"/info", "/status", "/time", "/config", "/casts"})
    if (path == known) return error(405, "bad_method", "Not supported here");
  return error(404, "not_found", "No such page");
}

}  // namespace core
