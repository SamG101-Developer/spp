# Build the test executable from tests/compiler only: the other
# folders hold suites run outside gtest, whose C and C++ sources
# are fixtures for the programs they build.
file(
  GLOB_RECURSE TEST_SOURCES
  CONFIGURE_DEPENDS
  "${CMAKE_CURRENT_SOURCE_DIR}/compiler/*.cpp"
)
add_executable(${PROJECT_NAME}_tests ${TEST_SOURCES})

# GTest configuration.
find_package(GTest REQUIRED)
target_link_libraries(
  ${PROJECT_NAME}_tests
  PRIVATE spp_lib spp_fuzz_targets GenEx::GenEx GTest::gtest GTest::gtest_main
)

# Include test frameworks for discovering tests.
include(CTest)
include(GoogleTest)
gtest_discover_tests(${PROJECT_NAME}_tests DISCOVERY_MODE PRE_TEST)
