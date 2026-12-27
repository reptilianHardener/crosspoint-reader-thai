#include "BookProgress.h"

#include <Epub.h>
#include <FsHelpers.h>
#include <HalStorage.h>
#include <Logging.h>
#include <Memory.h>
#include <Txt.h>
#include <Xtc.h>

#include <algorithm>

namespace {
uint32_t readLe32(const uint8_t* p) {
  return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
}
}  // namespace

int loadEpubProgress(const Epub& epub, bool* atEnd) {
  if (atEnd) *atEnd = false;
  uint8_t data[10]{};
  const std::string progressPath = epub.getCachePath() + "/progress.bin";
  HalFile file;
  if (!Storage.exists(progressPath.c_str()) || !Storage.openFileForRead("PROG", progressPath, file)) return -1;
  const int size = file.read(data, sizeof(data));
  if (size != 4 && size != 6 && size != 10) return -1;
  const int spine = data[0] | (data[1] << 8);
  const int page = data[2] | (data[3] << 8);
  const int total = size >= 6 ? data[4] | (data[5] << 8) : 0;
  if (epub.getSpineItemsCount() <= 0 || epub.getBookSize() == 0) return -1;
  if (spine > epub.getSpineItemsCount()) return -1;
  if (spine == epub.getSpineItemsCount()) {
    if (atEnd) *atEnd = true;
    return 100;
  }
  const float fraction = total > 0 && page != UINT16_MAX ? std::clamp(float(page) / total, 0.0f, 1.0f) : 0;
  return std::clamp(static_cast<int>(epub.calculateProgress(spine, fraction) * 100 + 0.5f), 0, 100);
}

int loadXtcProgress(const Xtc& xtc, bool* atEnd) {
  if (atEnd) *atEnd = false;
  uint8_t data[4]{};
  const std::string progressPath = xtc.getCachePath() + "/progress.bin";
  HalFile file;
  if (!Storage.exists(progressPath.c_str()) || !Storage.openFileForRead("PROG", progressPath, file) ||
      file.read(data, 4) != 4) {
    return -1;
  }
  const uint32_t current = readLe32(data);
  if (xtc.getPageCount() == 0) return -1;
  if (current >= xtc.getPageCount()) {
    if (atEnd) *atEnd = true;
    return 100;
  }
  return xtc.calculateProgress(current);
}

int loadBookProgress(const std::string& path, bool* atEnd) {
  if (atEnd) *atEnd = false;
  if (FsHelpers::hasReflowableBookExtension(path)) {
    // Reads sizes from book.bin without loading the book.
    const auto cache = Epub::findCachePath(path, "/.crosspoint");
    const std::string progressPath = cache + "/progress.bin";
    HalFile file;
    if (!Storage.exists(path.c_str()) || !Storage.exists(progressPath.c_str()) ||
        !Storage.openFileForRead("PROG", progressPath, file)) {
      return -1;
    }
    uint8_t data[10]{};
    const auto size = file.size();
    if ((size != 4 && size != 6 && size != 10) || file.read(data, size) != static_cast<int>(size)) return -1;
    file.close();
    const uint16_t spine = data[0] | (data[1] << 8);
    const int page = data[2] | (data[3] << 8);
    const int total = size >= 6 ? data[4] | (data[5] << 8) : 0;
    uint32_t before, through, bookSize, first;
    bool pastLastSpine = false;
    if (!BookMetadataCache::readProgressSizes(cache, spine, before, through, bookSize, first, &pastLastSpine))
      return -1;
    if (Txt::isTxtOrMd(path) && !Txt::validateCache(path, cache, first)) return -1;
    if (atEnd) *atEnd = pastLastSpine;
    const float fraction = total > 0 && page != UINT16_MAX ? std::clamp(float(page) / total, 0.0f, 1.0f) : 0;
    const float progress = (float(before) + fraction * float(through - before)) / float(bookSize);
    return std::clamp(static_cast<int>(progress * 100 + 0.5f), 0, 100);
  }
  if (FsHelpers::hasXtcExtension(path)) {
    auto xtc = makeUniqueNoThrow<Xtc>(path, "/.crosspoint");
    if (!xtc) {
      LOG_ERR("PROG", "OOM: XTC progress metadata");
      return -1;
    }
    const std::string progressPath = xtc->getCachePath() + "/progress.bin";
    if (!Storage.exists(progressPath.c_str()) || !xtc->load()) return -1;
    return loadXtcProgress(*xtc, atEnd);
  }
  return -1;
}
