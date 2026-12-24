#include "backup_clock.h"

#include <ctime>

namespace core {
namespace {

constexpr uint8_t kSeconds = 0x00, kMinutes = 0x01, kDay = 0x04, kControl = 0x07, kMemory = 0x20;
constexpr uint8_t kStart = 0x80;                                         // in the seconds
constexpr uint8_t kTwelveHour = 0x40;                                    // in the hours
constexpr uint8_t kRunning = 0x20, kPowerFail = 0x10, kUseCell = 0x08;  // in the weekday
constexpr uint8_t kControlIdle = 0x80;  // output pin released, crystal in use, no alarms

// How far the clock's ticks are from true seconds is kept in the chip's own
// battery-backed memory, so it stays with the time it belongs to.
constexpr uint8_t kMark = 0xC5;
void packLag(int lagMs, uint8_t out[4]) {
  out[0] = kMark;
  out[1] = static_cast<uint8_t>(lagMs);
  out[2] = static_cast<uint8_t>(lagMs >> 8);
  out[3] = static_cast<uint8_t>(~(out[0] + out[1] + out[2]));
}
int unpackLag(const uint8_t in[4]) {
  if (in[0] != kMark || in[3] != static_cast<uint8_t>(~(in[0] + in[1] + in[2]))) return 0;
  return static_cast<int16_t>(in[1] | in[2] << 8);
}

}  // namespace

BackupClock::State BackupClock::state() {
  State s;
  uint8_t r[7];
  if (!bus_.read(kSeconds, r, sizeof(r))) return s;
  s.found = true;
  s.running = (r[0] & kStart) && (r[3] & kRunning);
  s.cellInUse = r[3] & kUseCell;
  s.powerLost = r[3] & kPowerFail;
  // The rest matches the PCF85063's layout, except that its day comes before the
  // weekday and its top seconds bit means stopped.
  const uint8_t p[7] = {static_cast<uint8_t>((r[0] & 0x7F) | (s.running ? 0 : 0x80)),
                        r[1], r[2], r[4], r[3], r[5], r[6]};
  s.time = decodeRtc(p);
  if (r[2] & kTwelveHour) s.time.valid = false;  // never set like this here
  return s;
}

bool BackupClock::waitForTick(int limitMs, int64_t& epoch, int64_t& bootMs) {
  // Sampling holds the bus for tens of ms, five times a second. So look for a tick
  // between two quick readings first. Sampling can stay in step with the ticks and
  // hide every one, so after a few seconds accept a rougher measurement.
  constexpr int kPollMs = 5, kCloseMs = 25, kRoughMs = 100, kPatienceMs = 3000;
  const int64_t began = bus_.bootMs();
  State last = state();
  int64_t lastMs = bus_.bootMs();
  while (bus_.bootMs() - began < limitMs) {
    bus_.sleepMs(kPollMs);
    const State s = state();
    const int64_t now = bus_.bootMs();
    if (last.time.valid && s.time.valid && s.time.epoch == last.time.epoch + 1 &&
        now - lastMs <= (now - began < kPatienceMs ? kCloseMs : kRoughMs)) {
      epoch = s.time.epoch;
      bootMs = (now + lastMs) / 2;
      return true;
    }
    last = s;
    lastMs = now;
  }
  return false;
}

bool BackupClock::readOffset(int64_t& utcOffsetMs) {
  if (!state().time.valid) return false;
  int64_t epoch, bootMs;
  uint8_t memory[4];
  if (!waitForTick(1300, epoch, bootMs) || !bus_.read(kMemory, memory, sizeof(memory))) return false;
  utcOffsetMs = epoch * 1000 + unpackLag(memory) - bootMs;
  return true;
}

bool BackupClock::set(int64_t utcOffsetMs) {
  // The datasheet says to stop the oscillator before loading a new time.
  if (!put(kSeconds, 0) || !put(kControl, kControlIdle)) return false;
  for (int i = 0; i < 20 && (bus_.sleepMs(5), true); ++i) {
    uint8_t weekday;
    if (!bus_.read(0x03, &weekday, 1)) return false;
    if (!(weekday & kRunning)) break;
  }
  uint8_t memory[4] = {};
  if (!bus_.write(kMemory, memory, sizeof(memory))) return false;

  const int64_t second = (bus_.bootMs() + utcOffsetMs) / 1000 + 1;
  const time_t t = static_cast<time_t>(second);
  tm c;
  gmtime_r(&t, &c);
  // Writing the weekday also clears the power-fail flag.
  const uint8_t date[3] = {binToBcd(c.tm_mday), binToBcd(c.tm_mon + 1), binToBcd(c.tm_year % 100)};
  const uint8_t clock[3] = {binToBcd(c.tm_min), binToBcd(c.tm_hour),
                            static_cast<uint8_t>(kUseCell | (c.tm_wday + 1))};
  if (!bus_.write(kMinutes, clock, 3) || !bus_.write(kDay, date, 3)) return false;
  // Known fault: writing the month or year can change the day, so write it again.
  if (!put(kDay, date[0])) return false;

  const int64_t wait = second * 1000 - utcOffsetMs - bus_.bootMs();
  if (wait > 0) bus_.sleepMs(static_cast<int>(wait));
  if (!put(kSeconds, kStart | binToBcd(c.tm_sec))) return false;

  // The crystal takes a moment to start. Measure how late that made the clock.
  int64_t epoch, bootMs;
  if (!waitForTick(5000, epoch, bootMs)) return false;
  const int64_t lag = bootMs + utcOffsetMs - epoch * 1000;
  if (lag < -5000 || lag > 10000) return false;
  packLag(static_cast<int>(lag), memory);
  return bus_.write(kMemory, memory, sizeof(memory)) && state().cellInUse;
}

}  // namespace core
