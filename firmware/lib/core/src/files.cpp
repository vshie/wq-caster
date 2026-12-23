#include "files.h"

#include <ArduinoJson.h>

#include <cinttypes>
#include <cstdio>
#include <cstdlib>

namespace core {
namespace {

const char* const kPressureNames[] = {"auto", "bar30", "bar02", "barxt"};

void number(JsonVariantConst v, const char* field, float lo, float hi, float& out,
            std::vector<std::string>& problems) {
  if (v.isNull()) return;
  if (v.is<float>() && v.as<float>() >= lo && v.as<float>() <= hi) {
    out = v.as<float>();
  } else {
    problems.push_back(std::string(field) + " is not valid");
  }
}

void integer(JsonVariantConst v, const char* field, int lo, int hi, int& out,
             std::vector<std::string>& problems) {
  if (v.isNull()) return;
  if (v.is<int>() && v.as<int>() >= lo && v.as<int>() <= hi) {
    out = v.as<int>();
  } else {
    problems.push_back(std::string(field) + " is not valid");
  }
}

std::string pretty(JsonDocument& doc) {
  std::string s;
  serializeJsonPretty(doc, s);
  s += "\n";
  return s;
}

double rounded(float v, double scale) { return std::round(v * scale) / scale; }

}  // namespace

bool parseConfig(const std::string& json, Config& config, std::vector<std::string>& problems) {
  JsonDocument doc;
  if (deserializeJson(doc, json) || !doc.is<JsonObject>()) {
    problems.push_back("config.json cannot be read");
    return false;
  }

  JsonVariantConst unit = doc["unit"];
  if (!unit["name"].isNull()) {
    const std::string name = unit["name"].is<const char*>() ? unit["name"].as<std::string>() : "\n";
    if (validUnitName(name)) config.unitName = name;
    else problems.push_back("unit.name can have up to 24 plain letters, numbers and symbols");
  }
  if (unit["device"].is<const char*>()) config.device = unit["device"].as<std::string>();
  if (unit["setup_done"].is<bool>()) config.setupDone = unit["setup_done"];
  else if (!unit["setup_done"].isNull()) problems.push_back("unit.setup_done is not valid");
  JsonVariantConst theme = doc["page"]["theme"];
  if (theme == "dark" || theme == "light") config.lightTheme = theme == "light";
  else if (!theme.isNull()) problems.push_back("page.theme is not valid");

  number(doc["water"]["custom_density"], "water.custom_density", 900, 1300, config.customDensity,
         problems);
  JsonVariantConst water = doc["water"]["type"];
  if (!water.isNull()) {
    const std::string type = water.is<const char*>() ? water.as<std::string>() : "";
    if (type == "fresh" || type == "salt" || (type == "custom" && config.customDensity > 0)) {
      config.waterType = type;
    } else {
      problems.push_back(type == "custom" ? "water.custom_density is needed"
                                          : "water.type is not valid");
    }
  }
  config.cast.density = config.waterType == "fresh"  ? kDensityFresh
                        : config.waterType == "salt" ? kDensitySalt
                                                     : config.customDensity;

  JsonVariantConst sensor = doc["pressure_sensor"];
  if (!sensor.isNull()) {
    bool found = false;
    for (int i = 0; i < 4; ++i) {
      if (sensor == kPressureNames[i]) {
        config.pressure = static_cast<PressureChoice>(i);
        found = true;
      }
    }
    if (!found) problems.push_back("pressure_sensor is not valid");
  }

  JsonVariantConst ssid = doc["wifi"]["ssid"];
  if (!ssid.isNull()) {
    if (ssid.is<const char*>() && ssid.as<std::string>().size() <= 32) {
      config.ssid = ssid.as<std::string>();
    } else {
      problems.push_back("wifi.ssid is not valid");
    }
  }

  JsonVariantConst cast = doc["cast"];
  CastConfig c = config.cast;
  number(cast["start_depth_m"], "cast.start_depth_m", 0.05f, 5, c.startDepthM, problems);
  integer(cast["start_samples"], "cast.start_samples", 1, 25, c.startSamples, problems);
  number(cast["end_depth_m"], "cast.end_depth_m", 0.01f, 5, c.endDepthM, problems);
  number(cast["end_hold_s"], "cast.end_hold_s", 1, 120, c.endHoldS, problems);
  number(cast["fallback_depth_m"], "cast.fallback_depth_m", 0.05f, 5, c.fallbackDepthM, problems);
  number(cast["fallback_hold_s"], "cast.fallback_hold_s", 5, 120, c.fallbackHoldS, problems);
  number(cast["preroll_s"], "cast.preroll_s", 0, 30, c.prerollS, problems);
  if (c.endDepthM < c.startDepthM) {
    config.cast = c;
  } else {
    // A cast would end the moment it started.
    problems.push_back("cast.end_depth_m must be less than start_depth_m");
  }

  JsonVariantConst display = doc["display"];
  integer(display["brightness"], "display.brightness", 20, 255, config.brightness, problems);
  int rotation = config.rotationDeg;
  integer(display["rotation_deg"], "display.rotation_deg", 0, 270, rotation, problems);
  if (rotation % 90 == 0) {
    config.rotationDeg = rotation;
  } else {
    problems.push_back("display.rotation_deg must be 0, 90, 180 or 270");
  }
  JsonVariantConst units = display["units"];
  if (units == "metric" || units == "imperial") {
    config.imperial = units == "imperial";
  } else if (!units.isNull()) {
    problems.push_back("display.units is not valid");
  }
  return true;
}

std::string writeConfig(const Config& c) {
  JsonDocument doc;
  doc["schema"] = 1;
  doc["unit"]["name"] = c.unitName;
  doc["unit"]["device"] = c.device;
  doc["unit"]["setup_done"] = c.setupDone;
  doc["page"]["theme"] = c.lightTheme ? "light" : "dark";
  doc["water"]["type"] = c.waterType;
  if (c.customDensity > 0) doc["water"]["custom_density"] = rounded(c.customDensity, 100);
  else doc["water"]["custom_density"] = nullptr;
  doc["pressure_sensor"] = kPressureNames[static_cast<int>(c.pressure)];
  doc["wifi"]["ssid"] = c.ssid;
  JsonObject cast = doc["cast"].to<JsonObject>();
  cast["start_depth_m"] = rounded(c.cast.startDepthM, 1000);
  cast["start_samples"] = c.cast.startSamples;
  cast["end_depth_m"] = rounded(c.cast.endDepthM, 1000);
  cast["end_hold_s"] = rounded(c.cast.endHoldS, 10);
  cast["fallback_depth_m"] = rounded(c.cast.fallbackDepthM, 1000);
  cast["fallback_hold_s"] = rounded(c.cast.fallbackHoldS, 10);
  cast["preroll_s"] = rounded(c.cast.prerollS, 10);
  JsonObject display = doc["display"].to<JsonObject>();
  display["brightness"] = c.brightness;
  display["units"] = c.imperial ? "imperial" : "metric";
  display["rotation_deg"] = c.rotationDeg;
  return pretty(doc);
}

bool validUnitName(const std::string& name) {
  if (name.size() > 24) return false;
  // Plain characters only: the caster's own screen has no others.
  for (char ch : name)
    if (ch < ' ' || ch > '~') return false;
  return name.empty() || (name.front() != ' ' && name.back() != ' ');
}

bool claimConfig(Config& c, const Config& own, const std::string& device) {
  if (c.device == device) return false;
  if (!c.device.empty()) {
    c.unitName = own.unitName;
    c.setupDone = own.setupDone;
    c.ssid = own.ssid;  // or two casters could share a network name
  }
  c.device = device;
  return true;
}

const char* const kCsvHeader =
    "time_utc,t_boot_ms,phase,pressure_mbar,depth_m,temp_c,ptemp_c,ax_g,ay_g,az_g,"
    "gx_dps,gy_dps,gz_dps,battery_v,battery_pct,ext_power\n";

std::string isoTime(int64_t utcMs) {
  int64_t days = utcMs / 86400000, ms = utcMs % 86400000;
  if (ms < 0) { ms += 86400000; --days; }
  // Inverse of civilToEpoch.
  const int64_t z = days + 719468;
  const int64_t era = (z >= 0 ? z : z - 146096) / 146097;
  const int doe = static_cast<int>(z - era * 146097);
  const int yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  const int doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  const int mp = (5 * doy + 2) / 153;
  const int day = doy - (153 * mp + 2) / 5 + 1;
  const int month = mp < 10 ? mp + 3 : mp - 9;
  const int year = static_cast<int>(yoe + era * 400) + (month <= 2);
  const int s = static_cast<int>(ms / 1000);
  char b[64];
  std::snprintf(b, sizeof(b), "%04d-%02d-%02dT%02d:%02d:%02d.%03dZ", year, month, day, s / 3600,
                s / 60 % 60, s % 60, static_cast<int>(ms % 1000));
  return b;
}

std::string csvRow(const Record& r, bool utcKnown, int64_t utcOffsetMs) {
  const Sample& s = r.s;
  std::string row;
  row.reserve(160);
  char b[48];
  const auto cell = [&](float v, int digits) {
    row += ',';
    if (!std::isfinite(v)) return;
    std::snprintf(b, sizeof(b), "%.*f", digits, static_cast<double>(v));
    row += b;
  };
  if (utcKnown) row += isoTime(s.bootMs + utcOffsetMs);
  std::snprintf(b, sizeof(b), ",%" PRId64 ",%s", s.bootMs, r.pre ? "pre" : "cast");
  row += b;
  cell(s.pressureMbar, 2);
  cell(r.depthM, 3);
  cell(s.tempC, 4);
  cell(s.pressureTempC, 2);
  for (float v : s.motion.accel) cell(s.motionOk ? v : NAN, 4);
  for (float v : s.motion.gyro) cell(s.motionOk ? v : NAN, 2);
  cell(s.power.external ? NAN : s.power.volts, 2);
  row += ',';
  if (!s.power.external && s.power.percent >= 0) row += std::to_string(s.power.percent);
  row += s.power.external ? ",1\n" : ",0\n";
  return row;
}

bool parseCsvRow(const std::string& line, int64_t& bootMs, bool& pre, float& depthM) {
  std::vector<std::string> cells(1);
  for (char c : line) {
    if (c == ',') cells.emplace_back();
    else if (c != '\n' && c != '\r') cells.back() += c;
  }
  if (cells.size() != 16 || (cells[2] != "pre" && cells[2] != "cast")) return false;
  char* end = nullptr;
  bootMs = std::strtoll(cells[1].c_str(), &end, 10);
  if (cells[1].empty() || *end) return false;
  pre = cells[2] == "pre";
  depthM = cells[4].empty() ? NAN : std::strtof(cells[4].c_str(), nullptr);
  return true;
}

std::string writeMeta(const CastInfo& i) {
  JsonDocument doc;
  doc["schema"] = 1;
  doc["cast_id"] = i.id;
  doc["device"] = i.device;
  doc["unit_name"] = i.unitName;
  doc["firmware"] = i.firmware;
  doc["boot"] = i.boot;
  doc["boot_token"] = i.bootToken;
  doc["state"] = i.state;
  doc["start_t_boot_ms"] = i.startMs;
  doc["end_t_boot_ms"] = i.endMs;
  if (i.utcKnown) {
    doc["start_utc"] = isoTime(i.startMs + i.utcOffsetMs);
    doc["end_utc"] = isoTime(i.endMs + i.utcOffsetMs);
    doc["utc_offset_ms"] = i.utcOffsetMs;
    doc["time_source"] = i.timeSource;
    doc["csv_has_utc"] = i.csvHasUtc;
  } else {
    doc["start_utc"] = nullptr;
    doc["end_utc"] = nullptr;
  }
  doc["pressure_sensor"] = i.pressureSensor;
  doc["temperature_sensor"] = i.tempSensor;
  doc["water_type"] = i.waterType;
  doc["density_kg_m3"] = rounded(i.density, 100);
  doc["surface_mbar"] = rounded(i.surfaceMbar, 100);
  doc["surface_source"] = name(i.zeroSource);
  doc["max_depth_m"] = rounded(i.maxDepthM, 1000);
  doc["rows"] = i.rows;
  doc["missed_samples"] = i.missed;
  doc["rows_not_saved"] = i.lost;
  doc["end_reason"] = name(i.endReason);
  JsonArray flags = doc["flags"].to<JsonArray>();
  if (i.zeroUncertain) flags.add("p0_uncertain");
  if (i.state != "open" && i.shortCast()) flags.add("short");
  if (i.state == "recovered") flags.add("recovered");
  if (i.missed || i.lost) flags.add("incomplete");
  return pretty(doc);
}

bool parseMeta(const std::string& json, CastInfo& i) {
  JsonDocument doc;
  if (deserializeJson(doc, json) || !doc["cast_id"].is<const char*>()) return false;
  i.id = doc["cast_id"].as<std::string>();
  i.device = doc["device"] | "";
  i.unitName = doc["unit_name"] | "";
  i.firmware = doc["firmware"] | "";
  i.boot = doc["boot"] | 0u;
  i.bootToken = doc["boot_token"] | "";
  i.state = doc["state"] | "open";
  i.startMs = doc["start_t_boot_ms"] | int64_t{0};
  i.endMs = doc["end_t_boot_ms"] | int64_t{0};
  i.utcKnown = doc["utc_offset_ms"].is<int64_t>();
  i.utcOffsetMs = doc["utc_offset_ms"] | int64_t{0};
  i.timeSource = doc["time_source"] | "";
  i.csvHasUtc = doc["csv_has_utc"] | false;
  i.pressureSensor = doc["pressure_sensor"] | "";
  i.tempSensor = doc["temperature_sensor"] | "";
  i.waterType = doc["water_type"] | "";
  i.density = doc["density_kg_m3"] | kDensitySalt;
  i.surfaceMbar = doc["surface_mbar"] | NAN;
  i.maxDepthM = doc["max_depth_m"] | 0.0f;
  i.rows = doc["rows"] | 0u;
  i.missed = doc["missed_samples"] | 0u;
  i.lost = doc["rows_not_saved"] | 0u;
  const std::string source = doc["surface_source"] | "";
  for (ZeroSource s : {ZeroSource::Measured, ZeroSource::Saved, ZeroSource::Standard})
    if (source == name(s)) i.zeroSource = s;
  const std::string reason = doc["end_reason"] | "";
  for (EndReason r : {EndReason::None, EndReason::Surfaced, EndReason::Settled,
                      EndReason::SensorLost, EndReason::PowerLost})
    if (reason == name(r)) i.endReason = r;
  i.zeroUncertain = false;
  for (JsonVariantConst f : doc["flags"].as<JsonArrayConst>())
    if (f == "p0_uncertain") i.zeroUncertain = true;
  return true;
}

std::string makeCastId(const std::string& device, uint32_t boot, uint32_t cast, uint16_t random) {
  char b[64];
  std::snprintf(b, sizeof(b), "%s-%04" PRIu32 "-%03" PRIu32 "-%04X", device.c_str(), boot, cast,
                static_cast<unsigned>(random));
  return b;
}

}  // namespace core
