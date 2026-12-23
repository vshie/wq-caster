// Cast files and power loss, in a temporary folder. Build: see README.md.
#include <sys/stat.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>

#include "store.h"

using namespace core;
namespace fsys = std::filesystem;
static int failures = 0;
#define CHECK(cond) \
  do { if (!(cond)) { std::printf("FAIL line %d: %s\n", __LINE__, #cond); ++failures; } } while (0)

static std::string freshRoot() {
  char t[] = "/tmp/wqstoreXXXXXX";
  return mkdtemp(t);
}
static CastInfo sampleInfo() {
  CastInfo i;
  i.id = "7F3A-0001-001-ABCD";
  i.startMs = 1000;
  i.surfaceMbar = 1013;
  return i;
}
static Record rowAt(int k) {
  Record r;
  r.s.bootMs = 1000 + k * 200;
  r.s.pressureMbar = 1013 + k;
  r.depthM = k * 0.01f;
  return r;
}
static CastInfo metaOf(const std::string& root, const std::string& id) {
  std::string json;
  CastInfo i;
  CHECK(readFile(root + "/casts/" + id + "/meta.json", json) && parseMeta(json, i));
  return i;
}
static int lines(const std::string& path) {
  std::ifstream f(path);
  std::string s;
  int n = 0;
  while (std::getline(f, s)) ++n;
  return n;
}

static void normal() {
  const std::string root = freshRoot();
  CastStore store(root);
  CHECK(store.prepare() && store.countCasts() == 0 && store.recover().empty());
  CastInfo i = sampleInfo();
  CHECK(store.start(i) && metaOf(root, i.id).state == "open");
  for (int k = 0; k < 50; ++k) CHECK(store.append(rowAt(k)));
  i.state = "closed";
  i.rows = 50;
  CHECK(store.end(i) && store.countCasts() == 1 && store.recover().empty());
  CHECK(metaOf(root, i.id).state == "closed" && metaOf(root, i.id).rows == 50);
  CHECK(lines(root + "/casts/" + i.id + "/data.csv") == 51);
  fsys::remove_all(root);
}

// Copies the card as it would be found after losing power `rows` rows in, with
// `cut` bytes missing from the end of the data.
static void powerLoss(int rows, int cut, int expectRows) {
  const std::string root = freshRoot(), after = freshRoot();
  const std::string id = sampleInfo().id, csv = "/casts/" + id + "/data.csv";
  CastStore live(root);
  CHECK(live.start(sampleInfo()));
  for (int k = 0; k < rows; ++k) live.append(rowAt(k));
  CHECK(live.flush());
  fsys::copy(root, after, fsys::copy_options::recursive | fsys::copy_options::overwrite_existing);
  fsys::resize_file(after + csv, fsys::file_size(after + csv) - cut);
  CastStore store(after);
  CHECK(store.recover() == id);
  const CastInfo i = metaOf(after, id);
  CHECK(i.state == "recovered" && i.endReason == EndReason::PowerLost);
  CHECK(static_cast<int>(i.rows) == expectRows && lines(after + csv) == expectRows + 1);
  if (expectRows) CHECK(i.endMs == 1000 + (expectRows - 1) * 200);
  CHECK(store.recover().empty());  // only once
  fsys::remove_all(root);
  fsys::remove_all(after);
}

// Power lost between deleting the old metadata and renaming the new.
static void lostDuringRename() {
  const std::string root = freshRoot();
  CastInfo i = sampleInfo();
  CastStore store(root);
  store.start(i);
  store.append(rowAt(0));
  i.state = "closed";
  store.end(i);
  const std::string meta = root + "/casts/" + i.id + "/meta.json";
  fsys::rename(meta, meta + ".tmp");
  std::ofstream(root + "/system/open_cast.txt") << i.id;
  CHECK(store.recover() == i.id && metaOf(root, i.id).state == "closed");
  fsys::remove_all(root);
}

static void noCard() {
  CastStore store("/nonexistent");
  CHECK(!store.start(sampleInfo()) && !store.append(rowAt(0)) && store.lost() == 1);
  CHECK(!store.flush() && !store.end(sampleInfo()));
}

static void fullCard() {
  // /dev/full accepts opens and fails writes, like a full or removed card.
  const std::string root = freshRoot();
  CastStore store(root);
  store.prepare();
  const std::string id = sampleInfo().id;
  mkdir((root + "/casts/" + id).c_str(), 0777);
  CHECK(symlink("/dev/full", (root + "/casts/" + id + "/data.csv").c_str()) == 0);
  CHECK(!store.start(sampleInfo()));
  for (int k = 0; k < 5; ++k) store.append(rowAt(k));
  CHECK(!store.flush() && store.lost() == 5);
  fsys::remove_all(root);
}

// A whole simulated cast through detection and onto the card.
static void wholeCast() {
  struct ToStore : CastSink {
    CastStore& s;
    std::string id;
    explicit ToStore(CastStore& store) : s(store) {}
    void onStart(const CastInfo& i) override { id = i.id; CHECK(s.start(i)); }
    void onRecord(const Record& r) override { CHECK(s.append(r)); }
    void onEnd(const CastInfo& i) override { CHECK(s.end(i)); }
  };
  const std::string root = freshRoot();
  CastStore store(root);
  store.prepare();
  ToStore sink(store);
  CastSession session({}, NAN, CastInfo{}, [] { return makeCastId("7F3A", 1, 1, 0xABCD); }, sink);
  for (int k = 0; k < 120 * kSampleHz; ++k) {
    const float t = k / float(kSampleHz);
    const float depth = t < 30 ? 0 : t < 50 ? (t - 30) * 0.5f : t < 70 ? (70 - t) * 0.5f : 0;
    Sample s;
    s.bootMs = 1000 + k * 200;
    s.pressureMbar = 1013 + depth * 100.91f;
    s.tempC = 15 - depth * 0.3f;
    session.process(s);
  }
  const CastInfo i = metaOf(root, sink.id);
  CHECK(i.state == "closed" && std::fabs(i.maxDepthM - 10) < 0.11f && i.lost == 0 && i.missed == 0);
  CHECK(lines(root + "/casts/" + sink.id + "/data.csv") == static_cast<int>(i.rows) + 1);
  // About 40 s in the water, 5 s of pre-roll and 10 s confirming the surface.
  CHECK(i.rows > 53 * kSampleHz && i.rows < 57 * kSampleHz);
  fsys::remove_all(root);
}

static void addCast(CastStore& store, const std::string& id, uint32_t boot, const std::string& token,
                    int rows = 5) {
  CastInfo i = sampleInfo();
  i.id = id;
  i.boot = boot;
  i.bootToken = token;
  CHECK(store.start(i));
  for (int k = 0; k < rows; ++k) store.append(rowAt(k));
  i.state = "closed";
  i.rows = rows;
  i.endMs = 1000 + (rows - 1) * 200;
  CHECK(store.end(i));
}
static std::string firstRow(const CastStore& store, const std::string& id) {
  std::ifstream f(store.dataPath(id));
  std::string s;
  std::getline(f, s);
  std::getline(f, s);
  return s;
}

static void lateSync() {
  const std::string root = freshRoot();
  CastStore store(root);
  const auto go = [] { return true; };
  const int64_t offset = 1798054182000;  // 2026-12-23T19:29:42Z
  addCast(store, "7F3A-0001-001-AAAA", 1, "old");
  addCast(store, "7F3A-0002-001-BBBB", 2, "now");
  addCast(store, "7F3A-0002-002-CCCC", 2, "now");
  addCast(store, "7F3A-0002-001-DDDD", 2, "erased");  // same boot number, other power-up
  const auto all = store.list();
  CHECK(all.size() == 4 && all[0].id == "7F3A-0002-002-CCCC" && all[3].id == "7F3A-0001-001-AAAA");

  auto r = store.applyTime("now", offset, "browser", false);
  CHECK(r.corrected == 2 && r.unknown == 2);
  // Interrupted: nothing changes and it can be tried again.
  CHECK(!store.fillNextCsv([] { return false; }));
  CHECK(firstRow(store, "7F3A-0002-002-CCCC").rfind(",1000,", 0) == 0);
  while (store.fillNextCsv(go)) {}
  CHECK(firstRow(store, "7F3A-0002-001-BBBB").rfind("2026-12-23T19:29:43.000Z,1000,cast,", 0) == 0);
  CHECK(firstRow(store, "7F3A-0001-001-AAAA").rfind(",1000,", 0) == 0);
  CHECK(lines(store.dataPath("7F3A-0002-001-BBBB")) == 6);
  CHECK(metaOf(root, "7F3A-0002-001-BBBB").csvHasUtc);

  // A second sync leaves times alone unless told to reapply.
  r = store.applyTime("now", offset + 5000, "browser", false);
  CHECK(r.corrected == 0 && !store.fillNextCsv(go));
  r = store.applyTime("now", offset + 5000, "browser", true);
  while (store.fillNextCsv(go)) {}
  CHECK(r.corrected == 2);
  CHECK(firstRow(store, "7F3A-0002-001-BBBB").rfind("2026-12-23T19:29:48.000Z,1000,", 0) == 0);

  // Power lost after the old CSV was deleted, before the new one was renamed.
  store.applyTime("now", offset, "browser", true);
  const std::string csv = store.dataPath("7F3A-0002-002-CCCC");
  fsys::rename(csv, csv + ".tmp");
  while (store.fillNextCsv(go)) {}
  CHECK(firstRow(store, "7F3A-0002-002-CCCC").rfind("2026-12-23T19:29:43.000Z,", 0) == 0);

  CHECK(store.remove("7F3A-0001-001-AAAA") && store.countCasts() == 3);
  CHECK(!store.remove("7F3A-0001-001-AAAA") && !store.remove(""));

  // A cast that starts after the sync has UTC from its first row.
  CastInfo i = sampleInfo();
  i.id = "7F3A-0002-003-EEEE";
  i.utcKnown = i.csvHasUtc = true;
  i.utcOffsetMs = offset;
  store.start(i);
  store.append(rowAt(0));
  CHECK(!store.remove(i.id));  // being recorded
  i.state = "closed";
  store.end(i);
  CHECK(firstRow(store, i.id).rfind("2026-12-23T19:29:43.000Z,1000,", 0) == 0);

  // One unreadable file does not stop the others.
  store.applyTime("now", offset, "browser", true);
  fsys::remove(csv);
  while (store.fillNextCsv(go)) {}
  CHECK(metaOf(root, "7F3A-0002-001-BBBB").csvHasUtc);
  CHECK(!metaOf(root, "7F3A-0002-002-CCCC").csvHasUtc);
  fsys::remove_all(root);
}

int main() {
  lateSync();
  normal();
  wholeCast();
  powerLoss(100, 0, 100);
  powerLoss(100, 10, 99);
  powerLoss(100, 1, 99);
  powerLoss(0, 0, 0);
  lostDuringRename(); noCard(); fullCard();
  std::printf(failures ? "%d checks failed\n" : "All store checks passed\n", failures);
  return failures != 0;
}
