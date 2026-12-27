#include "ReplacedBookCache.h"

#include <HalStorage.h>
#include <Logging.h>

#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace {

constexpr char PROGRESS_FILE[] = "/progress.bin";
constexpr char LEGACY_SOURCE_FILE[] = "/source.bin";

// Length of "epub_<path-hash>_" in a "epub_<path-hash>_<size>_<mtime>" name. 0 for any other
// name, and for size 0: the book could not be read, so nothing is known to have replaced it.
size_t samePathPrefixLength(const std::string& name) {
  if (!name.starts_with("epub_")) return 0;
  const size_t sizeStart = name.find('_', 5);
  if (sizeStart == std::string::npos) return 0;
  const size_t timeStart = name.find('_', sizeStart + 1);
  if (timeStart == std::string::npos || name.compare(sizeStart, timeStart - sizeStart, "_0") == 0) return 0;
  return sizeStart + 1;
}

// The caches of other files at the path cachePath belongs to. Normally at most one.
std::vector<std::string> earlierCaches(const std::string& cachePath) {
  std::vector<std::string> earlier;
  const size_t slash = cachePath.find_last_of('/');
  if (slash == std::string::npos) return earlier;
  const std::string root = cachePath.substr(0, slash);
  const std::string name = cachePath.substr(slash + 1);
  const size_t prefixLength = samePathPrefixLength(name);
  if (prefixLength == 0) return earlier;

  HalFile dir = Storage.open(root.c_str());
  if (!dir || !dir.isDirectory()) return earlier;
  char entryName[96];
  for (HalFile entry = dir.openNextFile(); entry; entry = dir.openNextFile()) {
    if (!entry.isDirectory()) continue;
    entry.getName(entryName, sizeof(entryName));
    if (strncmp(entryName, name.c_str(), prefixLength) != 0 || name == entryName) continue;
    earlier.push_back(root + "/" + entryName);
  }
  return earlier;
}

void removeCaches(const std::vector<std::string>& paths) {
  for (const auto& path : paths) {
    if (!Storage.removeDir(path.c_str())) LOG_ERR("RBC", "Failed to remove old cache %s", path.c_str());
  }
}

bool moveProgress(const std::string& from, const std::string& cachePath) {
  const bool created = !Storage.exists(cachePath.c_str()) && Storage.mkdir(cachePath.c_str());
  const std::string target = cachePath + PROGRESS_FILE;
  if (Storage.rename(from.c_str(), target.c_str())) return true;
  // An empty cache left here would hide the legacy one from Epub::findCachePath.
  if (created) Storage.removeDir(cachePath.c_str());
  LOG_ERR("RBC", "Failed to move progress %s -> %s", from.c_str(), target.c_str());
  return false;
}

}  // namespace

bool ReplacedBookCache::adoptProgress(const std::string& cachePath) {
  if (Storage.exists((cachePath + PROGRESS_FILE).c_str())) return false;
  // Collected first: the directory must not change while it is read.
  const std::vector<std::string> earlier = earlierCaches(cachePath);

  std::string newest;
  uint32_t newestTime = 0;
  for (const auto& path : earlier) {
    const std::string progress = path + PROGRESS_FILE;
    if (!Storage.exists(progress.c_str())) continue;
    HalFile file;
    if (!Storage.openFileForRead("RBC", progress, file)) return false;  // keep it for the next open
    const uint32_t time = file.modificationTime();
    if (newest.empty() || time > newestTime) {
      newest = progress;
      newestTime = time;
    }
  }
  // After a failed move the earlier caches stay: they still hold the position.
  if (!newest.empty() && !moveProgress(newest, cachePath)) return false;
  removeCaches(earlier);
  return !newest.empty();
}

void ReplacedBookCache::removeEarlier(const std::string& cachePath) { removeCaches(earlierCaches(cachePath)); }

bool ReplacedBookCache::discardStaleLegacy(const std::string& legacyPath, const std::string& cachePath) {
  const std::string sourceFile = legacyPath + LEGACY_SOURCE_FILE;
  if (!Storage.exists(sourceFile.c_str())) return false;
  uint32_t built[2] = {};  // size, modification time (0 when the card had none)
  {
    HalFile file;
    if (!Storage.openFileForRead("RBC", sourceFile, file) ||
        file.read(reinterpret_cast<uint8_t*>(built), sizeof(built)) != static_cast<int>(sizeof(built))) {
      return false;
    }
  }
  const size_t timeStart = cachePath.find_last_of('_');
  const size_t sizeStart = timeStart == std::string::npos ? timeStart : cachePath.find_last_of('_', timeStart - 1);
  if (sizeStart == std::string::npos) return false;
  const auto size = static_cast<uint32_t>(strtoull(cachePath.c_str() + sizeStart + 1, nullptr, 10));
  const auto time = static_cast<uint32_t>(strtoul(cachePath.c_str() + timeStart + 1, nullptr, 10));
  const bool sameTime = built[1] == time || built[1] == 0 || time == 0;
  if (built[0] == size && sameTime) {
    Storage.remove(sourceFile.c_str());  // the new name takes over its job
    return false;
  }
  const std::string progress = legacyPath + PROGRESS_FILE;
  if (Storage.exists(progress.c_str()) && !moveProgress(progress, cachePath)) return false;
  removeCaches({legacyPath});
  return true;
}
