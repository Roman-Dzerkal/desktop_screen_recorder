# Native tests of the macOS plugin, without Flutter. They build the files of
# the Swift package's desktop_screen_recorder_core and
# desktop_screen_recorder_webp targets (the shared code through its generated
# wrappers) and include the tests of common/:
#
#   cmake -S macos/test -B build/macos-test -G Ninja && cmake --build build/macos-test
#   ./build/macos-test/dsr_macos_test
#   ./build/macos-test/dsr_macos_acceptance   # records the real screen
cmake_minimum_required(VERSION 3.18)
project(desktop_screen_recorder_macos_tests LANGUAGES C CXX OBJC OBJCXX)

set(CMAKE_OSX_DEPLOYMENT_TARGET "14.0" CACHE STRING "" FORCE)

include("${CMAKE_CURRENT_SOURCE_DIR}/../../common/common.cmake")
set(DSR_PACKAGE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../desktop_screen_recorder/Sources")
set(DSR_CORE_DIR "${DSR_PACKAGE_DIR}/desktop_screen_recorder_core")
set(DSR_WEBP_DIR "${DSR_PACKAGE_DIR}/desktop_screen_recorder_webp")

include(FetchContent)
# googletest 1.11.0 asks for a CMake version that CMake 4 no longer supports.
set(CMAKE_POLICY_VERSION_MINIMUM 3.5)
FetchContent_Declare(
  googletest
  URL https://github.com/google/googletest/archive/release-1.11.0.zip
)
set(INSTALL_GTEST OFF CACHE BOOL "Disable installation of googletest" FORCE)
FetchContent_MakeAvailable(googletest)

file(GLOB_RECURSE DSR_WEBP_SOURCES CONFIGURE_DEPENDS "${DSR_WEBP_DIR}/*.c")
add_library(dsr_macos_webp STATIC ${DSR_WEBP_SOURCES})
target_include_directories(dsr_macos_webp
  PRIVATE "${DSR_WEBP_DIR}"
  PUBLIC "${DSR_WEBP_DIR}/include")

file(GLOB_RECURSE DSR_CORE_SOURCES CONFIGURE_DEPENDS
  "${DSR_CORE_DIR}/*.mm" "${DSR_CORE_DIR}/*.cpp")

add_executable(dsr_macos_test
  ${DSR_CORE_SOURCES}
  ${DSR_COMMON_TEST_SOURCES}
  audio_file_test.mm
  channel_handler_test.mm
  dsr_channel_test.mm
  mac_audio_sources_test.mm
  mac_recording_session_test.mm
  main_queue_dispatcher_test.mm
  monitor_test.mm
  presence_watched_capture_test.mm
  screenshot_test.mm
  system_picker_test.mm
  vt_video_encoder_test.mm
  window_list_test.mm
)
target_compile_features(dsr_macos_test PRIVATE cxx_std_20)
target_compile_options(dsr_macos_test PRIVATE -Wall -Werror
  $<$<COMPILE_LANGUAGE:OBJCXX>:-fobjc-arc>)
# The package's own search paths first. The tests include "src/..." from
# common/ and from the core target, and "test/..." from common/ and macos/.
target_include_directories(dsr_macos_test PRIVATE
  "${DSR_CORE_DIR}/common_include"
  "${DSR_CORE_DIR}/src"
  "${DSR_CORE_DIR}/include"
  ${DSR_COMMON_INCLUDE_DIRS}
  "${DSR_CORE_DIR}"
  "${CMAKE_CURRENT_SOURCE_DIR}/..")
set(DSR_MACOS_FRAMEWORKS
  "-framework Foundation" "-framework AppKit" "-framework AVFoundation" "-framework CoreGraphics"
  "-framework CoreMedia" "-framework CoreVideo" "-framework ImageIO" "-framework ScreenCaptureKit"
  "-framework UniformTypeIdentifiers" "-framework VideoToolbox")
target_link_libraries(dsr_macos_test PRIVATE dsr_macos_webp gtest_main gmock
  ${DSR_MACOS_FRAMEWORKS})

# Records the real screen; see acceptance_test.mm.
add_executable(dsr_macos_acceptance ${DSR_CORE_SOURCES}
  acceptance_main.mm
  acceptance_test.mm
  audio_acceptance_test.mm
  options_acceptance_test.mm
  screenshot_acceptance_test.mm
  source_acceptance_test.mm)
target_compile_features(dsr_macos_acceptance PRIVATE cxx_std_20)
target_compile_options(dsr_macos_acceptance PRIVATE -Wall -Werror
  $<$<COMPILE_LANGUAGE:OBJCXX>:-fobjc-arc>)
get_target_property(DSR_TEST_INCLUDE_DIRS dsr_macos_test INCLUDE_DIRECTORIES)
target_include_directories(dsr_macos_acceptance PRIVATE ${DSR_TEST_INCLUDE_DIRS})
target_link_libraries(dsr_macos_acceptance PRIVATE dsr_macos_webp gtest
  ${DSR_MACOS_FRAMEWORKS})

enable_testing()
include(GoogleTest)
gtest_discover_tests(dsr_macos_test)
