// Config, CSV and metadata formats. See planning.md sections 6 and 7.
#pragma once
#include <string>
#include <vector>

#include "cast.h"

namespace core {

enum class PressureChoice { Auto, Bar30, Bar02, BarXT };

struct Config {
  std::string waterType = "salt";  // fresh, salt or custom
  float customDensity = 0;         // 0 when unset
  PressureChoice pressure = PressureChoice::Auto;
  std::string ssid;                // empty means WQ-Caster-<device>
  CastConfig cast;                 // cast.density follows the water type
  int brightness = 200;
  bool imperial = false;
  int rotationDeg = 0;
};

// Applies `json` on top of `config`. Bad or missing fields keep their current
// value and add a line to `problems`. Returns false if it is not a JSON object,
// leaving `config` unchanged.
bool parseConfig(const std::string& json, Config& config, std::vector<std::string>& problems);
std::string writeConfig(const Config& config);

extern const char* const kCsvHeader;
// Without a known offset the time_utc column is left empty.
std::string csvRow(const Record& r, bool utcKnown = false, int64_t utcOffsetMs = 0);
std::string isoTime(int64_t utcMs);

std::string writeMeta(const CastInfo& info);
bool parseMeta(const std::string& json, CastInfo& info);

// Reads the fields needed to rebuild metadata after a power loss.
bool parseCsvRow(const std::string& line, int64_t& bootMs, bool& pre, float& depthM);

std::string makeCastId(const std::string& device, uint32_t boot, uint32_t cast, uint16_t random);

}  // namespace core
