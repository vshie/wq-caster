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

int main() {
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
