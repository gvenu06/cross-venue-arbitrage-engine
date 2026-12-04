cmake_minimum_required(VERSION 3.20)
project(cross_venue_arbitrage_engine CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()
set(CMAKE_CXX_FLAGS_RELEASE "-O2 -DNDEBUG")

include(FetchContent)
FetchContent_Declare(json URL https://github.com/nlohmann/json/releases/download/v3.11.3/json.tar.xz)
FetchContent_Declare(googletest GIT_REPOSITORY https://github.com/google/googletest.git GIT_TAG v1.15.2)
FetchContent_MakeAvailable(json googletest)

find_package(OpenSSL REQUIRED)
find_package(Threads REQUIRED)

add_library(arb src/rules.cpp src/matcher.cpp src/feeds.cpp src/ws_client.cpp src/kalshi_auth.cpp src/engine.cpp)
target_include_directories(arb PUBLIC include)
target_link_libraries(arb PUBLIC nlohmann_json::nlohmann_json OpenSSL::SSL OpenSSL::Crypto Threads::Threads)

add_executable(arb_engine src/main.cpp)
target_link_libraries(arb_engine PRIVATE arb)

add_executable(arb_replay bench/replay.cpp)
target_link_libraries(arb_replay PRIVATE arb)

add_executable(arb_check_pairs src/check_pairs.cpp)
target_link_libraries(arb_check_pairs PRIVATE arb)

enable_testing()
add_executable(arb_tests tests/test_arb.cpp)
target_link_libraries(arb_tests PRIVATE arb GTest::gtest_main)
include(GoogleTest)
gtest_discover_tests(arb_tests)
