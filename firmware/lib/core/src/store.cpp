#include "store.h"

#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>

namespace core {
namespace {

bool isFolder(const std::string& path) {
  struct stat st {};
  return stat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}
bool makeFolder(const std::string& path) {
  return isFolder(path) || mkdir(path.c_str(), 0777) == 0;
}

}  // namespace

bool readFile(const std::string& path, std::string& out) {
  FILE* f = std::fopen(path.c_str(), "rb");
  if (!f) return false;
  out.clear();
  char b[512];
  size_t n;
  while ((n = std::fread(b, 1, sizeof(b), f)) > 0) out.append(b, n);
  const bool ok = !std::ferror(f);
  std::fclose(f);
  return ok;
}

bool replaceFile(const std::string& path, const std::string& contents) {
  const std::string tmp = path + ".tmp";
  FILE* f = std::fopen(tmp.c_str(), "wb");
  if (!f) return false;
  bool ok = std::fwrite(contents.data(), 1, contents.size(), f) == contents.size();
  ok = std::fflush(f) == 0 && ok;
  ok = fsync(fileno(f)) == 0 && ok;
  ok = std::fclose(f) == 0 && ok;
  if (!ok) return false;
  // FAT cannot rename over an existing file. Readers fall back to the .tmp.
  unlink(path.c_str());
  return std::rename(tmp.c_str(), path.c_str()) == 0;
}

bool CastStore::prepare() {
  return makeFolder(root_ + "/casts") && makeFolder(root_ + "/system");
}

int CastStore::countCasts() const {
  DIR* d = opendir((root_ + "/casts").c_str());
  if (!d) return 0;
  int n = 0;
  while (const dirent* e = readdir(d))
    if (e->d_name[0] != '.') ++n;
  closedir(d);
  return n;
}

void CastStore::logEvent(int64_t bootMs, uint32_t boot, const std::string& text) {
  FILE* f = std::fopen((root_ + "/system/events.log").c_str(), "ab");
  if (!f) return;
  std::fprintf(f, "boot %lu, %lld ms: %s\n", static_cast<unsigned long>(boot),
               static_cast<long long>(bootMs), text.c_str());
  std::fclose(f);
}

bool CastStore::start(const CastInfo& info) {
  close();
  id_ = info.id;
  lost_ = 0;
  unflushed_ = 0;
  utcKnown_ = info.utcKnown;
  utcOffsetMs_ = info.utcOffsetMs;
  if (!prepare() || !makeFolder(dir(id_))) return false;
  if (!replaceFile(marker(), id_) || !replaceFile(dir(id_) + "/meta.json", writeMeta(info))) {
    return false;
  }
  file_ = std::fopen((dir(id_) + "/data.csv").c_str(), "wb");
  if (!file_ || std::fputs(kCsvHeader, file_) < 0) {
    close();
    return false;
  }
  return flush();
}

bool CastStore::append(const Record& r) {
  if (!file_) {
    ++lost_;
    return false;
  }
  const std::string row = csvRow(r, utcKnown_, utcOffsetMs_);
  if (std::fwrite(row.data(), 1, row.size(), file_) != row.size()) {
    ++lost_;
    return false;
  }
  ++unflushed_;
  return true;
}

bool CastStore::flush() {
  if (id_.empty()) return false;
  if (!file_) file_ = std::fopen((dir(id_) + "/data.csv").c_str(), "ab");
  if (!file_) return false;
  if (std::fflush(file_) == 0 && fsync(fileno(file_)) == 0) {
    unflushed_ = 0;
    return true;
  }
  // Rows since the last good flush may be gone. Count them, and reopen the file
  // next time.
  lost_ += unflushed_;
  unflushed_ = 0;
  std::fclose(file_);
  file_ = nullptr;
  return false;
}

void CastStore::close() {
  if (file_) std::fclose(file_);
  file_ = nullptr;
}

bool CastStore::end(CastInfo info) {
  const bool ok = flush();
  close();
  info.lost += lost_;
  id_.clear();
  if (!ok) return false;
  if (!replaceFile(dir(info.id) + "/meta.json", writeMeta(info))) return false;
  unlink(marker().c_str());
  return true;
}

std::string CastStore::recover() {
  std::string id, json;
  if (!readFile(marker(), id) && !readFile(marker() + ".tmp", id)) return "";
  const std::string folder = dir(id);
  CastInfo info;
  const bool haveMeta = !id.empty() && ((readFile(folder + "/meta.json", json) && parseMeta(json, info)) ||
                                        (readFile(folder + "/meta.json.tmp", json) && parseMeta(json, info)));
  const auto clearMarker = [&] {
    unlink(marker().c_str());
    unlink((marker() + ".tmp").c_str());
  };
  if (!haveMeta) {
    clearMarker();
    return "";
  }

  if (info.state == "open") {
    const std::string csv = folder + "/data.csv";
    long goodBytes = 0;
    bool partial = false;
    info.rows = 0;
    info.maxDepthM = 0;
    info.endMs = info.startMs;
    if (FILE* f = std::fopen(csv.c_str(), "rb")) {
      char line[400];
      bool header = true;
      while (std::fgets(line, sizeof(line), f)) {
        const std::string s(line);
        int64_t t;
        bool pre;
        float depth;
        const bool whole = !s.empty() && s.back() == '\n';
        if (!whole || (!header && !parseCsvRow(s, t, pre, depth))) {
          partial = true;
          break;
        }
        goodBytes += static_cast<long>(s.size());
        if (!header) {
          ++info.rows;
          info.endMs = t;
          if (std::isfinite(depth)) info.maxDepthM = std::max(info.maxDepthM, depth);
        }
        header = false;
      }
      std::fclose(f);
    }
    // Cut off a half-written last row.
    if (partial && truncate(csv.c_str(), goodBytes) != 0) return "";
    info.state = "recovered";
    info.endReason = EndReason::PowerLost;
  }
  // Written even if the cast had closed, in case the final rename was cut off.
  if (!replaceFile(folder + "/meta.json", writeMeta(info))) return "";
  clearMarker();
  return id;
}

bool CastStore::load(const std::string& id, CastInfo& info) const {
  std::string json;
  const std::string meta = dir(id) + "/meta.json";
  return (readFile(meta, json) && parseMeta(json, info)) ||
         (readFile(meta + ".tmp", json) && parseMeta(json, info));
}

std::vector<CastInfo> CastStore::list() const {
  std::vector<std::string> ids;
  if (DIR* d = opendir((root_ + "/casts").c_str())) {
    while (const dirent* e = readdir(d))
      if (e->d_name[0] != '.') ids.emplace_back(e->d_name);
    closedir(d);
  }
  std::vector<CastInfo> casts;
  for (const auto& id : ids) {
    CastInfo info;
    if (load(id, info)) casts.push_back(std::move(info));
  }
  // IDs hold zero-padded boot and cast numbers, so they sort by age.
  std::sort(casts.begin(), casts.end(), [](const CastInfo& a, const CastInfo& b) {
    return a.boot != b.boot ? a.boot > b.boot : a.id > b.id;
  });
  return casts;
}

bool CastStore::remove(const std::string& id) {
  if (id.empty() || id == id_ || !isFolder(dir(id))) return false;
  for (const char* f : {"/data.csv", "/data.csv.tmp", "/meta.json", "/meta.json.tmp"})
    unlink((dir(id) + f).c_str());
  return rmdir(dir(id).c_str()) == 0;
}

CastStore::TimeResult CastStore::applyTime(const std::string& bootToken, int64_t utcOffsetMs,
                                           const std::string& source, bool reapply) {
  TimeResult result;
  for (CastInfo& c : list()) {
    if (c.state == "open") continue;
    const bool ours = !bootToken.empty() && c.bootToken == bootToken;
    if (ours && (!c.utcKnown || reapply)) {
      c.utcKnown = true;
      c.utcOffsetMs = utcOffsetMs;
      c.timeSource = source;
      c.csvHasUtc = false;
      // Metadata first: if power fails before the CSV is rewritten, the offset
      // is safe and the CSV is finished later.
      if (replaceFile(dir(c.id) + "/meta.json", writeMeta(c))) ++result.corrected;
    }
    if (!c.utcKnown) ++result.unknown;
  }
  return result;
}

bool CastStore::fillCsv(CastInfo& info, const std::function<bool()>& keepGoing) {
  const std::string path = dataPath(info.id), tmp = path + ".tmp";
  FILE* in = std::fopen(path.c_str(), "rb");
  if (!in && std::rename(tmp.c_str(), path.c_str()) == 0) {
    // Power failed between deleting the old file and renaming the new one.
    in = std::fopen(path.c_str(), "rb");
  }
  if (!in) return false;
  FILE* out = std::fopen(tmp.c_str(), "wb");
  bool ok = out != nullptr;
  char line[400];
  int n = 0;
  while (ok && std::fgets(line, sizeof(line), in)) {
    if (n++ % 50 == 0 && !keepGoing()) {
      ok = false;
      break;
    }
    std::string s(line);
    int64_t t;
    bool pre;
    float depth;
    if (parseCsvRow(s, t, pre, depth)) s = isoTime(t + info.utcOffsetMs) + s.substr(s.find(','));
    ok = std::fwrite(s.data(), 1, s.size(), out) == s.size();
  }
  ok = ok && !std::ferror(in);
  std::fclose(in);
  if (out) {
    ok = std::fflush(out) == 0 && fsync(fileno(out)) == 0 && ok;
    ok = std::fclose(out) == 0 && ok;
  }
  if (!ok) {
    unlink(tmp.c_str());
    return false;
  }
  unlink(path.c_str());
  if (std::rename(tmp.c_str(), path.c_str()) != 0) return false;
  info.csvHasUtc = true;
  return replaceFile(dir(info.id) + "/meta.json", writeMeta(info));
}

bool CastStore::fillNextCsv(const std::function<bool()>& keepGoing) {
  for (CastInfo& c : list()) {
    if (c.state == "open" || !c.utcKnown || c.csvHasUtc) continue;
    if (fillCsv(c, keepGoing)) return true;
    if (!keepGoing()) return false;
    // This one cannot be written, so don't let it hold up the others.
  }
  return false;
}

}  // namespace core
