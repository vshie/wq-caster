#include "cast.h"

#include <algorithm>

namespace core {
namespace {
constexpr int kBootSamples = 2 * kSampleHz;
constexpr float kUnderwaterMbar = 1100;   // above any natural air pressure
constexpr float kStandardMbar = 1013.25f;
constexpr float kUncertainMbar = 30;
constexpr float kTrackMbarPerMin = 0.5f;
constexpr int kIgnoreRecent = 10 * kSampleHz;
constexpr int kLostMs = 60000;
constexpr float kDropMbar = 5;            // clearly below the surface reference
constexpr float kDropSteadyMbar = 2;
}  // namespace

const char* name(EndReason r) {
  switch (r) {
    case EndReason::Surfaced: return "surfaced";
    case EndReason::Settled: return "settled_near_surface";
    case EndReason::SensorLost: return "pressure_sensor_lost";
    case EndReason::PowerLost: return "power_lost";
    default: return "";
  }
}

const char* name(ZeroSource s) {
  switch (s) {
    case ZeroSource::Saved: return "saved";
    case ZeroSource::Standard: return "standard";
    default: return "measured";
  }
}

void CastDetector::push(float p) {
  hist_[head_] = p;
  head_ = (head_ + 1) % kHistory;
  if (count_ < kHistory) ++count_;
}

// Median of the samples aged [newest, oldest) in samples.
float CastDetector::median(int newest, int oldest) const {
  float tmp[kHistory];
  const int n = oldest - newest;
  for (int i = 0; i < n; ++i) tmp[i] = recent(newest + i);
  std::nth_element(tmp, tmp + n / 2, tmp + n);
  return tmp[n / 2];
}

void CastDetector::trackSurface(int64_t tMs) {
  // Air is the lowest pressure the unit can meet, so a steady reading clearly
  // below the reference means the reference was taken slightly underwater.
  constexpr int steady = 5 * kSampleHz;
  if (count_ >= steady) {
    float lo = recent(0), hi = lo;
    for (int i = 1; i < steady; ++i) {
      lo = std::min(lo, recent(i));
      hi = std::max(hi, recent(i));
    }
    if (hi < surface_ - kDropMbar && hi - lo < kDropSteadyMbar) {
      surface_ = median(0, steady);
      return;
    }
  }
  // Otherwise follow the weather slowly, ignoring the newest readings so that
  // the start of a descent never moves the reference.
  if (count_ < kIgnoreRecent + kBootSamples) return;
  const float target = median(kIgnoreRecent, count_);
  const float limit = kTrackMbarPerMin * std::min<int64_t>(tMs - lastMs_, 1000) / 60000.0f;
  surface_ += std::clamp(target - surface_, -limit, limit);
}

// True once the one-second averages have stayed near the surface and steady.
bool CastDetector::settled(float limitM) {
  const int need = std::clamp(static_cast<int>(cfg_.fallbackHoldS), 1, kSeconds);
  if (secondsCount_ < need) return false;
  float lo = INFINITY, hi = -INFINITY;
  for (int i = secondsCount_ - need; i < secondsCount_; ++i) {
    lo = std::min(lo, seconds_[i % kSeconds]);
    hi = std::max(hi, seconds_[i % kSeconds]);
  }
  return hi <= limitM && hi - lo < cfg_.fallbackBandM;
}

CastEvent CastDetector::begin() {
  state_ = CastState::Casting;
  reason_ = EndReason::None;
  nearSurfaceMs_ = -1;
  deepCount_ = 0;
  secondsCount_ = 0;
  secondSum_ = 0;
  secondN_ = 0;
  return CastEvent::Started;
}

CastEvent CastDetector::end(EndReason r) {
  reason_ = r;
  state_ = CastState::Surface;
  deepCount_ = 0;
  if (r != EndReason::SensorLost) {
    // Take a new zero now. Otherwise drift left from the cast could look like
    // the start of another one.
    const int n = std::min(count_, 5 * kSampleHz);
    surface_ = median(0, n);
    depth_ = 0;
    source_ = ZeroSource::Measured;
    uncertain_ = r == EndReason::Settled;
  }
  count_ = 0;
  return CastEvent::Ended;
}

CastEvent CastDetector::update(int64_t tMs, float p) {
  const bool good = std::isfinite(p) && p > 100 && p < 110000;
  if (!good) {
    depth_ = NAN;
    deepCount_ = 0;
    nearSurfaceMs_ = -1;
    const bool lost = state_ == CastState::Casting && tMs - lastGoodMs_ >= kLostMs;
    lastMs_ = tMs;
    return lost ? end(EndReason::SensorLost) : CastEvent::None;
  }
  push(p);
  lastGoodMs_ = tMs;

  if (state_ == CastState::Boot) {
    lastMs_ = tMs;
    if (count_ < kBootSamples) return CastEvent::None;
    const float now = median(0, count_);
    if (now > kUnderwaterMbar) {
      const bool haveSaved = std::isfinite(saved_);
      surface_ = haveSaved ? saved_ : kStandardMbar;
      source_ = haveSaved ? ZeroSource::Saved : ZeroSource::Standard;
      uncertain_ = true;
      depth_ = depthMetres(p, surface_, cfg_.density);
      return begin();
    }
    surface_ = now;
    source_ = ZeroSource::Measured;
    uncertain_ = std::isfinite(saved_) && std::fabs(now - saved_) > kUncertainMbar;
    state_ = CastState::Surface;
  }

  depth_ = depthMetres(p, surface_, cfg_.density);

  if (state_ == CastState::Surface) {
    deepCount_ = depth_ > cfg_.startDepthM ? deepCount_ + 1 : 0;
    if (deepCount_ >= cfg_.startSamples) {
      lastMs_ = tMs;
      return begin();
    }
    if (deepCount_ == 0) {
      trackSurface(tMs);
      depth_ = depthMetres(p, surface_, cfg_.density);
    }
    lastMs_ = tMs;
    return CastEvent::None;
  }

  lastMs_ = tMs;
  secondSum_ += depth_;
  if (++secondN_ == kSampleHz) {
    // Keep the index bounded while preserving its position in the ring.
    if (secondsCount_ >= 2 * kSeconds) secondsCount_ -= kSeconds;
    seconds_[secondsCount_++ % kSeconds] = secondSum_ / kSampleHz;
    secondSum_ = 0;
    secondN_ = 0;
  }
  // Pressure below the reference also counts: water can only raise it.
  if (depth_ <= cfg_.endDepthM) {
    if (nearSurfaceMs_ < 0) nearSurfaceMs_ = tMs;
    if (tMs - nearSurfaceMs_ >= cfg_.endHoldS * 1000) return end(EndReason::Surfaced);
  } else {
    nearSurfaceMs_ = -1;
  }
  // Without any measured zero, weather alone can be worth about 0.35 m.
  const float limit = source_ == ZeroSource::Standard ? 2 * cfg_.fallbackDepthM : cfg_.fallbackDepthM;
  if (settled(limit)) return end(EndReason::Settled);
  return CastEvent::None;
}

void CastSession::emit(const Sample& s, bool pre) {
  Record r{s, NAN, pre};
  if (std::isfinite(s.pressureMbar)) {
    r.depthM = depthMetres(s.pressureMbar, info_.surfaceMbar, info_.density);
    info_.maxDepthM = std::max(info_.maxDepthM, r.depthM);
  }
  ++info_.rows;
  sink_.onRecord(r);
}

void CastSession::applyPending() {
  if (!hasPending_) return;
  detector_.configure(pending_);
  base_.waterType = pendingWater_;
  hasPending_ = false;
}

void CastSession::configure(const CastConfig& cfg, const std::string& waterType) {
  pending_ = cfg;
  pendingWater_ = waterType;
  hasPending_ = true;
}

CastEvent CastSession::process(const Sample& s) {
  if (detector_.state() != CastState::Casting) applyPending();
  const CastEvent ev = detector_.update(s.bootMs, s.pressureMbar);

  if (ev == CastEvent::Started) {
    const CastConfig& cfg = detector_.config();
    // The samples that triggered the start belong to the cast itself.
    const int trigger = detector_.zeroSource() == ZeroSource::Measured
                            ? std::min(cfg.startSamples - 1, preCount_)
                            : preCount_;
    const int64_t earliest = s.bootMs - static_cast<int64_t>(cfg.prerollS * 1000);
    info_ = base_;
    info_.id = makeId_();
    info_.density = cfg.density;
    info_.surfaceMbar = detector_.surface();
    info_.zeroSource = detector_.zeroSource();
    info_.zeroUncertain = detector_.zeroUncertain();
    info_.startMs = trigger ? pre_[(preHead_ - trigger + kMaxPre) % kMaxPre].bootMs : s.bootMs;
    info_.endMs = s.bootMs;
    missedAtStart_ = s.missedTotal;
    sink_.onStart(info_);
    for (int age = preCount_; age > 0; --age) {
      const Sample& old = pre_[(preHead_ - age + kMaxPre) % kMaxPre];
      if (age <= trigger || old.bootMs >= earliest) emit(old, age > trigger);
    }
    preCount_ = 0;
  }

  if (ev == CastEvent::Ended || detector_.state() == CastState::Casting) {
    emit(s, false);
    info_.endMs = s.bootMs;
    info_.missed = s.missedTotal - missedAtStart_;
    if (ev == CastEvent::Ended) {
      info_.state = "closed";
      info_.endReason = detector_.endReason();
      sink_.onEnd(info_);
    }
    return ev;
  }

  pre_[preHead_] = s;
  preHead_ = (preHead_ + 1) % kMaxPre;
  if (preCount_ < kMaxPre) ++preCount_;
  return ev;
}

}  // namespace core
