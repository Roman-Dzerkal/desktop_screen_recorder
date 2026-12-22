# The Flutter tooling requires that developers have a version of Visual Studio
# installed that includes CMake 3.14 or later. You should not increase this
# version, as doing so will cause the plugin to fail to compile for some
# customers of the plugin.
cmake_minimum_required(VERSION 3.14)

# Project-level configuration.
set(PROJECT_NAME "desktop_screen_recorder")
project(${PROJECT_NAME} LANGUAGES CXX)

# Explicitly opt in to modern CMake behaviors to avoid warnings with recent
# versions of CMake.
cmake_policy(VERSION 3.14...3.25)

# This value is used when generating builds using this plugin, so it must
# not be changed
set(PLUGIN_NAME "desktop_screen_recorder_plugin")

# Any new source files that you add to the plugin should be added here.
list(APPEND PLUGIN_SOURCES
  "desktop_screen_recorder_plugin.cpp"
  "desktop_screen_recorder_plugin.h"
  "src/audio_device_provider.h"
  "src/audio_file_writer.h"
  "src/audio_file_writer_factory.cpp"
  "src/audio_file_writer_factory.h"
  "src/audio_mixer.cpp"
  "src/audio_mixer.h"
  "src/audio_recorder.cpp"
  "src/audio_recorder.h"
  "src/audio_sink.h"
  "src/audio_sink_fanout.h"
  "src/audio_source.h"
  "src/audio_timeline.cpp"
  "src/audio_timeline.h"
  "src/bitrate_policy.cpp"
  "src/bitrate_policy.h"
  "src/bgra_image.h"
  "src/capture_access.cpp"
  "src/capture_access.h"
  "src/capture_planner.cpp"
  "src/capture_planner.h"
  "src/capture_source.h"
  "src/capture_target.h"
  "src/clipboard.h"
  "src/d3d11_device.cpp"
  "src/d3d11_device.h"
  "src/error_from_exception.h"
  "src/fallback_video_encoder.cpp"
  "src/fallback_video_encoder.h"
  "src/frame_grabber.h"
  "src/frame_processor.h"
  "src/hardware_h264_encoder.cpp"
  "src/hardware_h264_encoder.h"
  "src/hresult_errors.cpp"
  "src/hresult_errors.h"
  "src/image_encoder.cpp"
  "src/image_encoder.h"
  "src/latest_frame_slot.cpp"
  "src/latest_frame_slot.h"
  "src/media_clock.h"
  "src/mf_audio_file_writer.cpp"
  "src/mf_audio_file_writer.h"
  "src/mf_common.cpp"
  "src/mf_common.h"
  "src/media_encoder.h"
  "src/mf_gpu_video_encoder.cpp"
  "src/mf_gpu_video_encoder.h"
  "src/mf_video_encoder.cpp"
  "src/mf_video_encoder.h"
  "src/monitor_provider.cpp"
  "src/monitor_provider.h"
  "src/pcm16.h"
  "src/pixel_format.h"
  "src/recorder_controller.cpp"
  "src/recorder_controller.h"
  "src/recorder_error.h"
  "src/recording_session.cpp"
  "src/recording_session.h"
  "src/recording_session_interface.h"
  "src/resolution_policy.cpp"
  "src/resolution_policy.h"
  "src/screenshot.h"
  "src/screenshot_service.cpp"
  "src/screenshot_service.h"
  "src/serial_executor.cpp"
  "src/serial_executor.h"
  "src/session_factory.cpp"
  "src/session_factory.h"
  "src/string_utils.h"
  "src/tracked_texture_pool.cpp"
  "src/tracked_texture_pool.h"
  "src/ui_dispatcher.h"
  "src/video_encoder.h"
  "src/video_processor_scaler.cpp"
  "src/video_processor_scaler.h"
  "src/wav_file_writer.cpp"
  "src/wav_file_writer.h"
  "src/wasapi_audio_device_provider.cpp"
  "src/wasapi_audio_device_provider.h"
  "src/wasapi_audio_source.cpp"
  "src/wasapi_audio_source.h"
  "src/wgc_capture.cpp"
  "src/wgc_capture.h"
  "src/wgc_frame_grabber.cpp"
  "src/wgc_frame_grabber.h"
  "src/webp_image_encoder.cpp"
  "src/webp_image_encoder.h"
  "src/wic_image_encoder.cpp"
  "src/wic_image_encoder.h"
  "src/win32_clipboard.cpp"
  "src/win32_clipboard.h"
  "src/win32_monitor_provider.cpp"
  "src/win32_monitor_provider.h"
  "src/win32_window_provider.cpp"
  "src/win32_window_provider.h"
  "src/window_ui_dispatcher.cpp"
  "src/window_ui_dispatcher.h"
  "src/window_provider.h"
)

# System libraries used by the native recorder (Direct3D 11, WinRT,
# Media Foundation).
set(PLUGIN_SYSTEM_LIBRARIES d3d11 dxgi windowsapp mfplat mfreadwrite mfuuid dwmapi windowscodecs)

# libwebp encodes WebP screenshots (Windows has no WebP encoder). Its sources
# are compiled into a static library here instead of add_subdirectory(), so
# its install rules do not copy headers and libraries into the app bundle.
# The decoder (src/dec) is only linked into the tests.
include(FetchContent)
FetchContent_Declare(
  libwebp
  URL https://github.com/webmproject/libwebp/archive/refs/tags/v1.5.0.zip
  # No CMakeLists.txt there: download only.
  SOURCE_SUBDIR do-not-add-subdirectory
)
FetchContent_MakeAvailable(libwebp)
enable_language(C)
file(GLOB DSR_WEBP_SOURCES
  "${libwebp_SOURCE_DIR}/sharpyuv/*.c"
  "${libwebp_SOURCE_DIR}/src/dec/*.c"
  "${libwebp_SOURCE_DIR}/src/dsp/*.c"
  "${libwebp_SOURCE_DIR}/src/enc/*.c"
  "${libwebp_SOURCE_DIR}/src/utils/*.c"
)
add_library(desktop_screen_recorder_webp STATIC ${DSR_WEBP_SOURCES})
target_include_directories(desktop_screen_recorder_webp
  PRIVATE "${libwebp_SOURCE_DIR}"
  PUBLIC "${libwebp_SOURCE_DIR}/src")

# C++/WinRT needs C++20: in C++17 mode it falls back to <experimental/coroutine>,
# which recent MSVC versions reject.
function(apply_plugin_settings TARGET)
  target_compile_features(${TARGET} PRIVATE cxx_std_20)
  # Keep windows.h from defining min/max macros that break std::min/std::max.
  target_compile_definitions(${TARGET} PRIVATE NOMINMAX)
  target_link_libraries(${TARGET} PRIVATE ${PLUGIN_SYSTEM_LIBRARIES})
  target_link_libraries(${TARGET} PRIVATE desktop_screen_recorder_webp)
endfunction()

# Define the plugin library target. Its name must not be changed (see comment
# on PLUGIN_NAME above).
add_library(${PLUGIN_NAME} SHARED
  "include/desktop_screen_recorder/desktop_screen_recorder_plugin_c_api.h"
  "desktop_screen_recorder_plugin_c_api.cpp"
  ${PLUGIN_SOURCES}
)

# Apply a standard set of build settings that are configured in the
# application-level CMakeLists.txt. This can be removed for plugins that want
# full control over build settings.
apply_standard_settings(${PLUGIN_NAME})

# Symbols are hidden by default to reduce the chance of accidental conflicts
# between plugins. This should not be removed; any symbols that should be
# exported should be explicitly exported with the FLUTTER_PLUGIN_EXPORT macro.
set_target_properties(${PLUGIN_NAME} PROPERTIES
  CXX_VISIBILITY_PRESET hidden)
target_compile_definitions(${PLUGIN_NAME} PRIVATE FLUTTER_PLUGIN_IMPL)

# Source include directories and library dependencies. Add any plugin-specific
# dependencies here.
target_include_directories(${PLUGIN_NAME} INTERFACE
  "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_link_libraries(${PLUGIN_NAME} PRIVATE flutter flutter_wrapper_plugin)
apply_plugin_settings(${PLUGIN_NAME})

# List of absolute paths to libraries that should be bundled with the plugin.
# This list could contain prebuilt libraries, or libraries created by an
# external build triggered from this build file.
set(desktop_screen_recorder_bundled_libraries
  ""
  PARENT_SCOPE
)

# === Tests ===
# These unit tests can be run from a terminal after building the example, or
# from Visual Studio after opening the generated solution file.

# Only enable test builds when building the example (which sets this variable)
# so that plugin clients aren't building the tests.
if (${include_${PROJECT_NAME}_tests})
set(TEST_RUNNER "${PROJECT_NAME}_test")
enable_testing()

# Add the Google Test dependency.
set(CMAKE_POLICY_VERSION_MINIMUM 3.5)
include(FetchContent)
FetchContent_Declare(
  googletest
  URL https://github.com/google/googletest/archive/release-1.11.0.zip
)
# Prevent overriding the parent project's compiler/linker settings
set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
# Disable install commands for gtest so it doesn't end up in the bundle.
set(INSTALL_GTEST OFF CACHE BOOL "Disable installation of googletest" FORCE)
FetchContent_MakeAvailable(googletest)

# The plugin's C API is not very useful for unit testing, so build the sources
# directly into the test binary rather than using the DLL.
add_executable(${TEST_RUNNER}
  test/acceptance_test.cpp
  test/audio_file_writer_test.cpp
  test/audio_mixer_test.cpp
  test/audio_sync_test.cpp
  test/audio_test_utils.h
  test/audio_timeline_test.cpp
  test/bitrate_policy_test.cpp
  test/clipboard_test.cpp
  test/desktop_screen_recorder_plugin_test.cpp
  test/fake_audio_device_provider.h
  test/fake_audio_source.h
  test/fake_monitor_provider.h
  test/fake_screenshot.h
  test/fake_recording_session.h
  test/fake_window_provider.h
  test/fallback_video_encoder_test.cpp
  test/frame_grabber_test.cpp
  test/image_encoder_test.cpp
  test/image_test_utils.h
  test/mf_gpu_video_encoder_test.cpp
  test/mf_video_encoder_test.cpp
  test/monitor_provider_test.cpp
  test/recorder_controller_test.cpp
  test/recording_session_test.cpp
  test/resolution_policy_test.cpp
  test/screenshot_service_test.cpp
  test/session_factory_test.cpp
  test/test_utils.h
  test/test_window.h
  test/video_processor_scaler_test.cpp
  test/wasapi_audio_source_test.cpp
  test/wgc_capture_test.cpp
  test/window_capture_test.cpp
  test/zero_copy_spike_test.cpp
  ${PLUGIN_SOURCES}
)
apply_standard_settings(${TEST_RUNNER})
target_include_directories(${TEST_RUNNER} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(${TEST_RUNNER} PRIVATE flutter_wrapper_plugin)
target_link_libraries(${TEST_RUNNER} PRIVATE gtest_main gmock)
apply_plugin_settings(${TEST_RUNNER})
# flutter_wrapper_plugin has link dependencies on the Flutter DLL.
add_custom_command(TARGET ${TEST_RUNNER} POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_if_different
  "${FLUTTER_LIBRARY}" $<TARGET_FILE_DIR:${TEST_RUNNER}>
)

# Enable automatic test discovery.
include(GoogleTest)
gtest_discover_tests(${TEST_RUNNER})
endif()
