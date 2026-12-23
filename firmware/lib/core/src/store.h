// Cast files on the SD card, using only standard file calls so that power loss
// can be tested on a computer.
#pragma once
#include <cstdio>
#include <string>

#include "files.h"

namespace core {

bool readFile(const std::string& path, std::string& out);
// Writes to a temporary file first, so a power cut leaves the old or new
// contents, never half of one.
bool replaceFile(const std::string& path, const std::string& contents);

class CastStore {
 public:
  // `root` is the mount point, without a trailing slash.
  explicit CastStore(std::string root) : root_(std::move(root)) {}
  ~CastStore() { close(); }

  bool prepare();                  // creates folders
  std::string recover();           // finishes a cast cut off by power loss; returns its ID or ""
  int countCasts() const;
  void logEvent(int64_t bootMs, uint32_t boot, const std::string& text);

  bool start(const CastInfo& info);
  bool append(const Record& r);
  bool flush();                    // call about once a second; retries after an error
  bool end(CastInfo info);
  bool recording() const { return file_ != nullptr; }
  uint32_t lost() const { return lost_; }

 private:
  std::string dir(const std::string& id) const { return root_ + "/casts/" + id; }
  std::string marker() const { return root_ + "/system/open_cast.txt"; }
  void close();

  std::string root_, id_;
  FILE* file_ = nullptr;
  uint32_t lost_ = 0;
  uint32_t unflushed_ = 0;
};

}  // namespace core
