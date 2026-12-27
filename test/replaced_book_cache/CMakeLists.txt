add_executable(ReplacedBookCacheTest
  ReplacedBookCacheTest.cpp
  ${REPO_ROOT}/lib/Epub/Epub/ReplacedBookCache.cpp
)
target_include_directories(ReplacedBookCacheTest PRIVATE
  ${REPO_ROOT}/lib/Epub
  ${REPO_ROOT}/test/library_builder/stubs
)
target_link_libraries(ReplacedBookCacheTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(ReplacedBookCacheTest)
