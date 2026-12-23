#include "sdcard.h"

#include <Arduino.h>
#include <SD.h>
#include <SD_MMC.h>
#include <SPI.h>

#include "../pins.h"

namespace sdcard {
namespace {
bool g_spi = false;
SPIClass g_bus(HSPI);  // SPI3. The display uses SPI2.
}  // namespace

bool begin() {
  // Drop any old mount first, or a card that was pulled out still looks present.
  if (g_spi) {
    SD.end();
    g_bus.end();
  } else {
    SD_MMC.end();
  }
  g_spi = false;
  SD_MMC.setPins(PIN_SD_CLK, PIN_SD_CMD, PIN_SD_D0);
  if (SD_MMC.begin("/sdcard", true)) return true;
  SD_MMC.end();
  g_spi = true;
  g_bus.begin(PIN_SD_CLK, PIN_SD_D0, PIN_SD_CMD, PIN_SD_D3);
  return SD.begin(PIN_SD_D3, g_bus, 20000000);
}

const char* mode() { return g_spi ? "SPI" : "SDMMC"; }
const char* mountPoint() { return g_spi ? "/sd" : "/sdcard"; }
fs::FS& fs() { return g_spi ? static_cast<fs::FS&>(SD) : static_cast<fs::FS&>(SD_MMC); }
uint64_t totalBytes() { return g_spi ? SD.totalBytes() : SD_MMC.totalBytes(); }
uint64_t usedBytes() { return g_spi ? SD.usedBytes() : SD_MMC.usedBytes(); }

bool selfTest(float& kbPerSecond, uint32_t& worstWriteMs) {
  constexpr size_t kBlock = 4096;
  constexpr int kBlocks = 256;
  const char* path = "/bringup/test.bin";
  static uint8_t block[kBlock];

  worstWriteMs = 0;
  File f = fs().open(path, FILE_WRITE);
  if (!f) return false;
  const uint32_t start = millis();
  bool ok = true;
  for (int i = 0; i < kBlocks && ok; ++i) {
    for (size_t j = 0; j < kBlock; ++j) block[j] = static_cast<uint8_t>(i * 31 + j);
    const uint32_t t = millis();
    ok = f.write(block, kBlock) == kBlock;
    f.flush();
    worstWriteMs = max<uint32_t>(worstWriteMs, millis() - t);
  }
  f.close();
  kbPerSecond = kBlocks * kBlock / 1.024f / max<uint32_t>(1, millis() - start);

  f = fs().open(path, FILE_READ);
  ok = ok && f;
  for (int i = 0; i < kBlocks && ok; ++i) {
    ok = f.read(block, kBlock) == kBlock;
    for (size_t j = 0; j < kBlock && ok; ++j) ok = block[j] == static_cast<uint8_t>(i * 31 + j);
  }
  if (f) f.close();
  fs().remove(path);
  return ok;
}

}  // namespace sdcard
