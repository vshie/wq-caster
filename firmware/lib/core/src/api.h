// The HTTP API (planning.md section 11), without any networking, so that it can
// be tested and served on a computer.
#pragma once
#include <string>
#include <vector>

#include "store.h"

namespace core {

// UTC as an offset from time since boot.
struct ClockState {
  bool known = false;
  int64_t offsetMs = 0;
  std::string source;    // browser, blueos, rtc or a client's own name
  int tzOffsetMin = 0;   // for showing local time only
};

struct DeviceStatus {
  std::string device, unitName, firmware, ssid, warning;
  std::string pressureSensor, tempSensor;
  CastState state = CastState::Boot;
  Sample sample;
  float depthM = NAN;
  int64_t bootMs = 0;
  uint64_t cardFree = 0, cardTotal = 0;
};

// What the API needs from the rest of the firmware.
class ApiHost {
 public:
  virtual ~ApiHost() = default;
  virtual DeviceStatus status() = 0;
  virtual ClockState clock() = 0;
  virtual void setClock(const ClockState& c) = 0;
  virtual std::string bootToken() = 0;
  virtual Config config() = 0;
  virtual bool saveConfig(const Config& c) = 0;
  // Card access. lockStore() returns null when there is no card, and must be
  // matched by unlockStore() either way.
  virtual CastStore* lockStore() = 0;
  virtual void unlockStore() = 0;
  virtual void castsChanged() = 0;  // times applied or a cast deleted
};

struct ApiRequest {
  std::string method, path, query, contentType, body;
};
struct ApiResponse {
  int status = 200;
  std::string body;
  std::string filePath;      // send this file instead of `body`
  std::string downloadName;
};

constexpr int64_t kEarliestUtcMs = 1798000000000;  // 2026-12-23: no real sync is older

ApiResponse handleApi(ApiHost& host, const ApiRequest& request);
bool validCastId(const std::string& id);
std::string downloadName(const CastInfo& c);

// Parses a Range header. Returns false if there is none, or it is not a single
// byte range, in which case the whole file should be sent. `satisfiable` is
// false when the range starts past the end.
bool parseRange(const std::string& header, int64_t size, int64_t& first, int64_t& last,
                bool& satisfiable);

}  // namespace core
