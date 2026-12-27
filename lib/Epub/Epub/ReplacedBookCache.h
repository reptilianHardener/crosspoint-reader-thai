#pragma once

#include <string>

// A book's cache directory is named after its path, size and modification time (see
// Epub::makeCachePath), so a book file replaced on the card starts with an empty cache.
namespace ReplacedBookCache {

// If cachePath has no saved reading position, moves one over from the cache of an earlier file
// at the same path and deletes the earlier caches. Returns true if a position was moved.
bool adoptProgress(const std::string& cachePath);

// Deletes the caches of earlier files at the same path, with their positions.
void removeEarlier(const std::string& cachePath);

// legacyPath is a cache from before the size and time were in the name; cachePath is the
// current name. Fork releases 2.0.0.11 to 2.0.0.29 left a source.bin in it with the size and
// time of the book it was built from. If the book has been replaced since, moves only the
// position to cachePath, deletes legacyPath and returns true. Otherwise returns false and the
// caller keeps the cache.
bool discardStaleLegacy(const std::string& legacyPath, const std::string& cachePath);

}  // namespace ReplacedBookCache
