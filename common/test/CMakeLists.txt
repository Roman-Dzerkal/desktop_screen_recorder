# Standalone build of the shared code and its tests, without Flutter:
#
#   cmake -S common/test -B build/common -G Ninja && cmake --build build/common
#   ./build/common/dsr_common_test
#
# On Windows the plugin's own test executable includes these tests as well.
cmake_minimum_required(VERSION 3.18)
project(desktop_screen_recorder_common_tests LANGUAGES CXX)

include("${CMAKE_CURRENT_SOURCE_DIR}/../common.cmake")
include("${CMAKE_CURRENT_SOURCE_DIR}/../webp.cmake")

# googletest 1.11.0 asks for a CMake version that CMake 4 no longer supports.
set(CMAKE_POLICY_VERSION_MINIMUM 3.5)
FetchContent_Declare(
  googletest
  URL https://github.com/google/googletest/archive/release-1.11.0.zip
)
set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
set(INSTALL_GTEST OFF CACHE BOOL "Disable installation of googletest" FORCE)
FetchContent_MakeAvailable(googletest)

find_package(Threads REQUIRED)
if(WIN32)
  set(DSR_PLATFORM_DIR "${DSR_COMMON_DIR}/../windows")
elseif(APPLE)
  # The headers of the macOS package's core target are in its src/.
  set(DSR_PLATFORM_DIR
    "${DSR_COMMON_DIR}/../macos/desktop_screen_recorder/Sources/desktop_screen_recorder_core")
else()
  set(DSR_PLATFORM_DIR "${DSR_COMMON_DIR}/../linux")
endif()

add_executable(dsr_common_test ${DSR_COMMON_SOURCES} ${DSR_COMMON_TEST_SOURCES})
target_compile_features(dsr_common_test PRIVATE cxx_std_20)
target_include_directories(dsr_common_test PRIVATE
  ${DSR_COMMON_INCLUDE_DIRS} "${DSR_PLATFORM_DIR}" "${DSR_PLATFORM_DIR}/src")
target_link_libraries(dsr_common_test PRIVATE
  desktop_screen_recorder_webp gtest_main gmock Threads::Threads)
if(MSVC)
  target_compile_definitions(dsr_common_test PRIVATE NOMINMAX)
  target_compile_options(dsr_common_test PRIVATE /W4 /WX)
  target_link_libraries(dsr_common_test PRIVATE windowsapp)
else()
  target_compile_options(dsr_common_test PRIVATE -Wall -Werror)
endif()

enable_testing()
include(GoogleTest)
gtest_discover_tests(dsr_common_test)
