// The carrier board's clock, against a simulated MCP7940N.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <initializer_list>

#include "backup_clock.h"

static int failures = 0;
#define CHECK(cond) \
  do { if (!(cond)) { std::printf("FAIL line %d: %s\n", __LINE__, #cond); ++failures; } } while (0)

struct FakeChip : core::ClockBus {
  uint8_t r[0x60] = {};
  int64_t now = 60000;           // time since boot
  bool started = false;          // the oscillator bit has been set
  int64_t startedAt = 0;
  int64_t nextTick = 0;
  int startupMs = 300;
  bool present = true, crystal = true;
  int busyEveryMs = 0;           // another task holding the bus for 45 ms

  FakeChip() { r[3] = 0x01; r[4] = 0x01; r[5] = 0x01; r[6] = 0x01; r[7] = 0x80; }

  void tick() {
    tm c{};
    c.tm_sec = core::bcdToBin(r[0] & 0x7F); c.tm_min = core::bcdToBin(r[1]);
    c.tm_hour = core::bcdToBin(r[2] & 0x3F); c.tm_mday = core::bcdToBin(r[4]);
    c.tm_mon = core::bcdToBin(r[5] & 0x1F) - 1; c.tm_year = 100 + core::bcdToBin(r[6]);
    const time_t t = timegm(&c) + 1;
    gmtime_r(&t, &c);
    r[0] = 0x80 | core::binToBcd(c.tm_sec); r[1] = core::binToBcd(c.tm_min);
    r[2] = core::binToBcd(c.tm_hour); r[4] = core::binToBcd(c.tm_mday);
    r[5] = core::binToBcd(c.tm_mon + 1); r[6] = core::binToBcd(c.tm_year - 100);
  }
  void advance(int64_t ms) {
    now += ms;
    const bool on = (r[0] & 0x80) && crystal;
    if (!on) { r[3] &= ~0x20; started = false; return; }
    if (!started) { started = true; startedAt = now; nextTick = now + startupMs + 1000; }
    if (now >= startedAt + startupMs) r[3] |= 0x20;
    while (nextTick <= now) { tick(); nextTick += 1000; }
  }
  void hold() {
    if (busyEveryMs && now % busyEveryMs < 45) advance(45 - now % busyEveryMs);
    advance(1);
  }
  bool read(uint8_t reg, uint8_t* d, int n) override {
    hold();
    if (!present) return false;
    std::memcpy(d, r + reg, n);
    return true;
  }
  bool write(uint8_t reg, const uint8_t* d, int n) override {
    hold();
    if (!present) return false;
    for (int i = 0; i < n; ++i) {
      const int a = reg + i;
      if (a == 3) r[3] = (r[3] & 0x20) | (d[i] & 0x0F);
      else r[a] = d[i];
      if (a == 5 || a == 6) r[4] = 0x02;  // the fault that changes the day
    }
    advance(0);
    return true;
  }
  int64_t bootMs() override { return now; }
  void sleepMs(int ms) override { CHECK(ms >= 0); advance(ms); }

  // Main power off for a while, then a new boot.
  void powerCycle(int64_t offMs) {
    if (!(r[3] & 0x08)) { *this = FakeChip(); return; }
    advance(offMs);
    r[3] |= 0x10;
    startedAt -= now - 700;
    nextTick -= now - 700;
    now = 700;
  }
};

// Sets the clock, removes power, and checks the time on the next start.
static void keepsTime(int64_t utcMs, int startupMs, int busyEveryMs) {
  FakeChip chip;
  chip.startupMs = startupMs;
  chip.busyEveryMs = busyEveryMs;
  core::BackupClock clock(chip);
  const int64_t offset = utcMs - chip.now;
  CHECK(clock.set(offset));
  CHECK(clock.state().running && clock.state().cellInUse && !clock.state().powerLost);
  const int64_t off = 3 * 86400000LL + 12345;
  const int64_t utcAtBoot = chip.now + offset + off;
  chip.powerCycle(off);
  const int64_t want = utcAtBoot - chip.now;
  int64_t got = 0;
  const int tolerance = busyEveryMs ? 50 : 15;
  chip.busyEveryMs = 0;  // sampling has not started yet
  CHECK(clock.state().powerLost && clock.readOffset(got));
  if (std::llabs(got - want) > tolerance) {
    std::printf("Off by %lld ms (start-up %d, busy %d)\n", static_cast<long long>(got - want), startupMs, busyEveryMs);
    ++failures;
  }
  // Setting it again, while it runs, must work too.
  CHECK(clock.set(want + 5000) && clock.readOffset(got) && std::llabs(got - want - 5000) <= 2 * tolerance);
}

int main() {
  for (int startup : {0, 300, 1500})
    for (int busy : {0, 200}) {
      keepsTime(1798144200250, startup, busy);
      keepsTime(1798761598900, startup, busy);  // over the new year
      keepsTime(1835395199100, startup, busy);  // into 29 February 2028
    }

  int64_t offset;
  FakeChip fresh;  // never set, as on a new board
  CHECK(core::BackupClock(fresh).state().found && !core::BackupClock(fresh).readOffset(offset));
  FakeChip twelve;  // set to 12-hour time by something else
  CHECK(core::BackupClock(twelve).set(1798144200000));
  twelve.r[2] |= 0x40;
  CHECK(!core::BackupClock(twelve).state().time.valid);
  FakeChip dead;
  dead.crystal = false;
  CHECK(!core::BackupClock(dead).set(1798144200000));
  CHECK(!core::BackupClock(dead).readOffset(offset));
  FakeChip none;
  none.present = false;
  CHECK(!core::BackupClock(none).state().found && !core::BackupClock(none).set(0));
  // The battery died while the power was off.
  FakeChip flat;
  CHECK(core::BackupClock(flat).set(1798144200000));
  flat = FakeChip();
  CHECK(!core::BackupClock(flat).readOffset(offset));

  std::printf(failures ? "%d checks failed\n" : "All clock checks passed\n", failures);
  return failures != 0;
}
