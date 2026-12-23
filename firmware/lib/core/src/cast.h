// Decides when a cast starts and ends, and turns samples into recorded rows.
// Hardware-independent: tested on a computer with simulated casts.
#pragma once
#include <cmath>
#include <cstdint>
#include <string>

#include "core.h"

namespace core {

constexpr int kSampleHz = 5;

struct CastConfig {
  float density = kDensitySalt;
  float startDepthM = 0.15f;
  int startSamples = 3;
  float endDepthM = 0.05f;
  float endHoldS = 10;
  float fallbackDepthM = 0.30f;
  float fallbackHoldS = 30;
  float fallbackBandM = 0.01f;  // 0.03 suits the coarser BarXT
  float prerollS = 5;
};

enum class CastState { Boot, Surface, Casting };
enum class CastEvent { None, Started, Ended };
enum class EndReason { None, Surfaced, Settled, SensorLost, PowerLost };
enum class ZeroSource { Measured, Saved, Standard };
const char* name(EndReason r);
const char* name(ZeroSource s);

class CastDetector {
 public:
  // `savedSurface` is the last surface pressure from flash, or NAN.
  explicit CastDetector(const CastConfig& cfg, float savedSurface = NAN)
      : cfg_(cfg), saved_(savedSurface) {}

  // Call once per sample. Pass NAN when the pressure reading failed.
  CastEvent update(int64_t tMs, float pressureMbar);

  void configure(const CastConfig& cfg) { cfg_ = cfg; }
  const CastConfig& config() const { return cfg_; }
  CastState state() const { return state_; }
  float surface() const { return surface_; }
  float depth() const { return depth_; }
  ZeroSource zeroSource() const { return source_; }
  bool zeroUncertain() const { return uncertain_; }
  EndReason endReason() const { return reason_; }

 private:
  static constexpr int kHistory = 60 * kSampleHz;
  static constexpr int kSeconds = 120;

  float recent(int age) const { return hist_[(head_ - 1 - age + 2 * kHistory) % kHistory]; }
  float median(int newest, int oldest) const;
  float metresToMbar(float m) const { return m * cfg_.density * 9.80665f / 100; }
  void push(float p);
  void trackSurface(int64_t tMs);
  bool settled(float limitM);
  CastEvent begin();
  CastEvent end(EndReason r);

  CastConfig cfg_;
  float saved_;
  CastState state_ = CastState::Boot;
  float surface_ = NAN;
  float depth_ = NAN;
  ZeroSource source_ = ZeroSource::Measured;
  bool uncertain_ = false;
  EndReason reason_ = EndReason::None;

  float hist_[kHistory];
  int head_ = 0;
  int count_ = 0;

  int64_t lastMs_ = 0;
  int64_t lastGoodMs_ = 0;
  int64_t nearSurfaceMs_ = -1;
  int deepCount_ = 0;
  // One-second averages, for judging steadiness without sensor noise.
  float seconds_[kSeconds];
  int secondsCount_ = 0;
  float secondSum_ = 0;
  int secondN_ = 0;
};

struct Sample {
  int64_t bootMs = 0;
  float pressureMbar = NAN;
  float pressureTempC = NAN;
  float tempC = NAN;
  bool motionOk = false;
  Motion motion{};
  Power power{};
  uint32_t missedTotal = 0;  // running count from the sampler
};

struct Record {
  Sample s;
  float depthM = NAN;
  bool pre = false;
};

struct CastInfo {
  std::string id, device, unitName, firmware, pressureSensor, tempSensor, waterType;
  uint32_t boot = 0;
  // Random per power-up. Unlike the counter it cannot repeat if flash is erased,
  // so it decides which casts a clock sync applies to.
  std::string bootToken;
  std::string state = "open";  // open, closed or recovered
  int64_t startMs = 0, endMs = 0;
  bool utcKnown = false;
  int64_t utcOffsetMs = 0;  // UTC milliseconds minus time since boot
  std::string timeSource;
  bool csvHasUtc = false;   // time_utc is filled in the CSV as well
  float density = kDensitySalt;
  float surfaceMbar = NAN;
  ZeroSource zeroSource = ZeroSource::Measured;
  bool zeroUncertain = false;
  float maxDepthM = 0;
  uint32_t rows = 0, missed = 0, lost = 0;
  EndReason endReason = EndReason::None;
  bool shortCast() const { return maxDepthM < 0.5f || endMs - startMs < 10000; }
};

class CastSink {
 public:
  virtual ~CastSink() = default;
  virtual void onStart(const CastInfo& info) = 0;
  virtual void onRecord(const Record& r) = 0;
  virtual void onEnd(const CastInfo& info) = 0;
};

// Feeds samples through the detector, keeps the pre-roll and drives a sink.
class CastSession {
 public:
  using IdMaker = std::string (*)();
  CastSession(const CastConfig& cfg, float savedSurface, const CastInfo& base, IdMaker makeId,
              CastSink& sink)
      : detector_(cfg, savedSurface), base_(base), makeId_(makeId), sink_(sink) {}

  CastEvent process(const Sample& s);
  // Applies at once at the surface, or when the current cast ends.
  void configure(const CastConfig& cfg, const std::string& waterType);
  void setSensors(const std::string& pressure, const std::string& temperature) {
    base_.pressureSensor = pressure;
    base_.tempSensor = temperature;
  }
  // These are used by casts that start from now on.
  void setUnitName(const std::string& name) { base_.unitName = name; }
  void setTime(int64_t utcOffsetMs, const std::string& source) {
    base_.utcKnown = true;
    base_.utcOffsetMs = utcOffsetMs;
    base_.timeSource = source;
    base_.csvHasUtc = true;
  }
  const CastDetector& detector() const { return detector_; }
  const CastInfo& info() const { return info_; }

 private:
  static constexpr int kMaxPre = 30 * kSampleHz;
  void emit(const Sample& s, bool pre);
  void applyPending();

  CastDetector detector_;
  CastInfo base_, info_;
  IdMaker makeId_;
  CastSink& sink_;
  Sample pre_[kMaxPre];
  int preHead_ = 0, preCount_ = 0;
  uint32_t missedAtStart_ = 0;
  CastConfig pending_;
  std::string pendingWater_;
  bool hasPending_ = false;
};

}  // namespace core
