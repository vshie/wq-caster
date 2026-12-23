#pragma once
#include <FS.h>

namespace sdcard {

// Mounts over 1-bit SDMMC, falling back to SPI.
// Safe to call again after a failure.
bool begin();
const char* mode();
const char* mountPoint();
fs::FS& fs();
uint64_t totalBytes();
uint64_t usedBytes();

// Writes, reads back and deletes a test file. Returns write speed in kB/s and
// the slowest single 4 kB write, or false on any mismatch.
bool selfTest(float& kbPerSecond, uint32_t& worstWriteMs);

}  // namespace sdcard
