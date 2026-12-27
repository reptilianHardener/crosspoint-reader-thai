#include <HalStorage.h>
#include <gtest/gtest.h>

#include <string>
#include <utility>

#include "Epub/ReplacedBookCache.h"

namespace {

const std::string ROOT = "/.crosspoint";
const std::string OLD_CACHE = ROOT + "/epub_123_1000_50";
const std::string NEW_CACHE = ROOT + "/epub_123_1001_60";

void addDir(const std::string& path) {
  fake::add(path + "/book.bin", "index");
  fake::files[path]->directory = true;
}

std::string contents(const std::string& path) {
  const auto it = fake::files.find(path);
  return it == fake::files.end() ? "" : std::string(it->second->bytes.begin(), it->second->bytes.end());
}

class ReplacedBookCacheTest : public testing::Test {
 protected:
  void SetUp() override {
    fake::reset();
    addDir(OLD_CACHE);
  }
};

}  // namespace

TEST_F(ReplacedBookCacheTest, MovesThePositionAndDeletesTheEarlierCache) {
  fake::add(OLD_CACHE + "/progress.bin", "position");
  addDir(ROOT + "/epub_1234_1000_50");  // another book whose hash starts the same
  addDir(ROOT + "/epub_123");           // path-only key: left to Epub::findCachePath
  EXPECT_TRUE(ReplacedBookCache::adoptProgress(NEW_CACHE));
  EXPECT_EQ(contents(NEW_CACHE + "/progress.bin"), "position");
  EXPECT_FALSE(Storage.exists(OLD_CACHE.c_str()));
  EXPECT_FALSE(Storage.exists((OLD_CACHE + "/book.bin").c_str()));
  EXPECT_TRUE(Storage.exists((ROOT + "/epub_1234_1000_50/book.bin").c_str()));
  EXPECT_TRUE(Storage.exists((ROOT + "/epub_123/book.bin").c_str()));
}

// Home may index the new file (for its cover) before the reader opens it.
TEST_F(ReplacedBookCacheTest, MovesThePositionIntoAnIndexedCache) {
  fake::add(OLD_CACHE + "/progress.bin", "position");
  addDir(NEW_CACHE);
  EXPECT_TRUE(ReplacedBookCache::adoptProgress(NEW_CACHE));
  EXPECT_EQ(contents(NEW_CACHE + "/progress.bin"), "position");
  EXPECT_TRUE(Storage.exists((NEW_CACHE + "/book.bin").c_str()));
}

TEST_F(ReplacedBookCacheTest, KeepsAPositionTheNewFileAlreadyHas) {
  fake::add(OLD_CACHE + "/progress.bin", "old");
  addDir(NEW_CACHE);
  fake::add(NEW_CACHE + "/progress.bin", "new");
  EXPECT_FALSE(ReplacedBookCache::adoptProgress(NEW_CACHE));
  EXPECT_EQ(contents(NEW_CACHE + "/progress.bin"), "new");
}

TEST_F(ReplacedBookCacheTest, TakesTheLatestOfSeveralPositions) {
  fake::add(OLD_CACHE + "/progress.bin", "latest", 9);
  addDir(ROOT + "/epub_123_900_40");
  fake::add(ROOT + "/epub_123_900_40/progress.bin", "earlier", 3);
  EXPECT_TRUE(ReplacedBookCache::adoptProgress(NEW_CACHE));
  EXPECT_EQ(contents(NEW_CACHE + "/progress.bin"), "latest");
  EXPECT_FALSE(Storage.exists((ROOT + "/epub_123_900_40").c_str()));
}

TEST_F(ReplacedBookCacheTest, KeepsTheEarlierCacheWhenTheMoveFails) {
  fake::add(OLD_CACHE + "/progress.bin", "position");
  fake::failRename = 0;
  EXPECT_FALSE(ReplacedBookCache::adoptProgress(NEW_CACHE));
  EXPECT_EQ(contents(OLD_CACHE + "/progress.bin"), "position");
}

// A book that cannot be read gets a "_0_0" key; its real cache must survive.
TEST_F(ReplacedBookCacheTest, IgnoresAnUnreadableBookAndAPathOnlyKey) {
  fake::add(OLD_CACHE + "/progress.bin", "position");
  EXPECT_FALSE(ReplacedBookCache::adoptProgress(ROOT + "/epub_123_0_0"));
  EXPECT_FALSE(ReplacedBookCache::adoptProgress(ROOT + "/epub_123"));
  EXPECT_EQ(contents(OLD_CACHE + "/progress.bin"), "position");
}

TEST_F(ReplacedBookCacheTest, RemoveEarlierDropsOldPositionsButNotTheCurrentCache) {
  fake::add(OLD_CACHE + "/progress.bin", "position");
  addDir(NEW_CACHE);
  ReplacedBookCache::removeEarlier(NEW_CACHE);
  EXPECT_FALSE(Storage.exists(OLD_CACHE.c_str()));
  EXPECT_TRUE(Storage.exists((NEW_CACHE + "/book.bin").c_str()));
}

class LegacyBookCacheTest : public testing::Test {
 protected:
  const std::string legacy = ROOT + "/epub_123";
  void SetUp() override {
    fake::reset();
    addDir(legacy);
    fake::add(legacy + "/progress.bin", "position");
  }
  void stamp(const uint32_t size, const uint32_t time) {
    const uint32_t values[] = {size, time};
    fake::add(legacy + "/source.bin", std::string(reinterpret_cast<const char*>(values), sizeof(values)));
  }
};

TEST_F(LegacyBookCacheTest, KeepsOnlyThePositionOfAReplacedBook) {
  for (const auto& [size, time] : {std::pair{1000u, 60u}, std::pair{1001u, 50u}}) {
    SetUp();
    stamp(size, time);
    EXPECT_TRUE(ReplacedBookCache::discardStaleLegacy(legacy, NEW_CACHE));
    EXPECT_EQ(contents(NEW_CACHE + "/progress.bin"), "position");
    EXPECT_FALSE(Storage.exists((NEW_CACHE + "/book.bin").c_str()));
    EXPECT_FALSE(Storage.exists(legacy.c_str()));
  }
}

TEST_F(LegacyBookCacheTest, KeepsTheCacheOfAnUnchangedBook) {
  EXPECT_FALSE(ReplacedBookCache::discardStaleLegacy(legacy, NEW_CACHE));  // no stamp
  for (const uint32_t time : {60u, 0u}) {                                  // 0: the card had no time
    stamp(1001, time);
    EXPECT_FALSE(ReplacedBookCache::discardStaleLegacy(legacy, NEW_CACHE));
    EXPECT_TRUE(Storage.exists((legacy + "/book.bin").c_str()));
    EXPECT_FALSE(Storage.exists((legacy + "/source.bin").c_str()));
  }
}

TEST_F(LegacyBookCacheTest, KeepsTheCacheWhenThePositionCannotBeMoved) {
  stamp(1000, 50);
  fake::failRename = 0;
  EXPECT_FALSE(ReplacedBookCache::discardStaleLegacy(legacy, NEW_CACHE));
  EXPECT_EQ(contents(legacy + "/progress.bin"), "position");
  EXPECT_FALSE(Storage.exists(NEW_CACHE.c_str()));
}
