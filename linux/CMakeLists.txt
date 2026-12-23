# 3.18: FetchContent's SOURCE_SUBDIR, for libwebp. Ubuntu 24.04, the oldest
# supported system, has 3.28.
cmake_minimum_required(VERSION 3.18)

# Project-level configuration.
set(PROJECT_NAME "desktop_screen_recorder")
project(${PROJECT_NAME} LANGUAGES CXX)

# This value is used when generating builds using this plugin, so it must
# not be changed.
set(PLUGIN_NAME "desktop_screen_recorder_plugin")

# Platform-independent code shared with Windows: ${DSR_COMMON_SOURCES}.
include("${CMAKE_CURRENT_SOURCE_DIR}/../common/common.cmake")
include("${CMAKE_CURRENT_SOURCE_DIR}/../common/webp.cmake")

# Any new source files that you add to the plugin should be added here.
list(APPEND PLUGIN_SOURCES
  ${DSR_COMMON_SOURCES}
  "src/arrival_clock.cc"
  "src/arrival_clock.h"
  "src/audio_track.cc"
  "src/audio_track.h"
  "src/backend.cc"
  "src/backend.h"
  "src/capture_factory.h"
  "src/capture_frame_grabber.cc"
  "src/capture_frame_grabber.h"
  "src/capture_source.h"
  "src/channel_codec.cc"
  "src/channel_codec.h"
  "src/channel_handler.cc"
  "src/channel_handler.h"
  "src/cursor_overlay.cc"
  "src/cursor_overlay.h"
  "src/display_server.h"
  "src/edid.cc"
  "src/edid.h"
  "src/error_from_exception.h"
  "src/event_sink.h"
  "src/executor_thread.h"
  "src/fl_event_sink.cc"
  "src/fl_event_sink.h"
  "src/frame_processor.h"
  "src/gst_audio_file_writer.cc"
  "src/gst_audio_file_writer.h"
  "src/gst_frame_converter.cc"
  "src/gst_frame_converter.h"
  "src/gst_image_encoder.cc"
  "src/gst_image_encoder.h"
  "src/gst_pipeline.cc"
  "src/gst_pipeline.h"
  "src/gst_ptr.h"
  "src/gtk_image_clipboard.cc"
  "src/gtk_image_clipboard.h"
  "src/image_converter.cc"
  "src/image_converter.h"
  "src/image_encoder.cc"
  "src/latest_frame_slot.cc"
  "src/latest_frame_slot.h"
  "src/linux_recording_session.cc"
  "src/linux_recording_session.h"
  "src/linux_session_factory.cc"
  "src/linux_session_factory.h"
  "src/main_context_dispatcher.cc"
  "src/main_context_dispatcher.h"
  "src/media_clock.h"
  "src/media_encoder.h"
  "src/monitor_provider.cc"
  "src/monitor_provider.h"
  "src/openh264_encoder.cc"
  "src/openh264_encoder.h"
  "src/output_file.cc"
  "src/output_file.h"
  "src/platform_types.h"
  "src/polled_capture.cc"
  "src/polled_capture.h"
  "src/pulse_audio_device_provider.cc"
  "src/pulse_audio_device_provider.h"
  "src/pulse_audio_source.cc"
  "src/pulse_audio_source.h"
  "src/pulse_audio_sources.cc"
  "src/pulse_audio_sources.h"
  "src/randr_monitor_provider.cc"
  "src/randr_monitor_provider.h"
  "src/region_capture.cc"
  "src/region_capture.h"
  "src/restore_token_store.cc"
  "src/restore_token_store.h"
  "src/screen_cast.h"
  "src/screen_cast_capture.cc"
  "src/screen_cast_capture.h"
  "src/screen_cast_portal.cc"
  "src/screen_cast_portal.h"
  "src/screenshot_service.cc"
  "src/screenshot_service.h"
  "src/stream_source.cc"
  "src/stream_source.h"
  "src/unsupported_backend.h"
  "src/video_encoder.h"
  "src/wayland_capture_factory.cc"
  "src/wayland_capture_factory.h"
  "src/window_provider.h"
  "src/x11_capture_factory.cc"
  "src/x11_capture_factory.h"
  "src/x11_composite.cc"
  "src/x11_composite.h"
  "src/x11_cursor.cc"
  "src/x11_cursor.h"
  "src/x11_grabber.cc"
  "src/x11_grabber.h"
  "src/x11_monitor_source.cc"
  "src/x11_monitor_source.h"
  "src/x11_window_provider.cc"
  "src/x11_window_provider.h"
  "src/x11_window_query.cc"
  "src/x11_window_query.h"
  "src/x11_window_source.cc"
  "src/x11_window_source.h"
  "src/xcb_display.cc"
  "src/xcb_display.h"
)

find_package(Threads REQUIRED)
find_package(PkgConfig REQUIRED)
# libgstreamer1.0-dev and libgstreamer-plugins-base1.0-dev.
pkg_check_modules(DSR_GSTREAMER REQUIRED IMPORTED_TARGET
  gstreamer-1.0>=1.24 gstreamer-app-1.0>=1.24 gstreamer-video-1.0>=1.24)
# Installed together with GTK.
pkg_check_modules(DSR_GIO REQUIRED IMPORTED_TARGET gio-2.0 gio-unix-2.0)
pkg_check_modules(DSR_X11 REQUIRED IMPORTED_TARGET x11 xrandr xfixes xcb xcb-shm)

# Settings of the plugin and of its tests.
function(apply_plugin_settings TARGET)
  target_compile_features(${TARGET} PRIVATE cxx_std_20)
  target_include_directories(${TARGET} PRIVATE
    ${DSR_COMMON_INCLUDE_DIRS}
    "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_SOURCE_DIR}/src")
  target_link_libraries(${TARGET} PRIVATE
    flutter PkgConfig::GTK desktop_screen_recorder_webp
    PkgConfig::DSR_GIO PkgConfig::DSR_GSTREAMER PkgConfig::DSR_X11 Threads::Threads)
endfunction()

# libflutter_linux_gtk.so exports an incomplete set of _Unwind_* functions. An
# executable that loads it before libgcc_s gets a mix of two unwinders, and the
# first C++ exception that is thrown ends the process, even inside a try block.
# Naming libgcc_s first gives the whole process the complete set.
set(DSR_UNWINDER_LINK_OPTIONS
  "LINKER:--push-state,--no-as-needed" "-lgcc_s" "LINKER:--pop-state")

# The plugin is a shared library, so libwebp must be position independent.
set_target_properties(desktop_screen_recorder_webp PROPERTIES
  POSITION_INDEPENDENT_CODE ON
  C_VISIBILITY_PRESET hidden)

# Define the plugin library target. Its name must not be changed (see comment
# on PLUGIN_NAME above).
add_library(${PLUGIN_NAME} SHARED
  "desktop_screen_recorder_plugin.cc"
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
apply_plugin_settings(${PLUGIN_NAME})
# The load order is decided by the executable, so this applies to the app.
target_link_options(${PLUGIN_NAME} INTERFACE ${DSR_UNWINDER_LINK_OPTIONS})
# Do not export the symbols of libwebp, which the app may also use.
target_link_options(${PLUGIN_NAME} PRIVATE "LINKER:--exclude-libs,ALL")

# List of absolute paths to libraries that should be bundled with the plugin.
# This list could contain prebuilt libraries, or libraries created by an
# external build triggered from this build file.
set(desktop_screen_recorder_bundled_libraries
  ""
  PARENT_SCOPE
)

# === Tests ===
# These unit tests can be run from a terminal after building the example.

# Only enable test builds when building the example (which sets this variable)
# so that plugin clients aren't building the tests.
if (${include_${PROJECT_NAME}_tests})
set(TEST_RUNNER "${PROJECT_NAME}_test")
enable_testing()

# Add the Google Test dependency.
# googletest 1.11.0 asks for a CMake version that CMake 4 no longer supports.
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

# The plugin's exported API is not very useful for unit testing, so build the
# sources directly into the test binary rather than using the shared library.
add_executable(${TEST_RUNNER}
  ${DSR_COMMON_TEST_SOURCES}
  test/acceptance_test.cc
  test/acceptance_utils.h
  test/arrival_clock_test.cc
  test/audio_test_utils.cc
  test/audio_test_utils.h
  test/capture_frame_grabber_test.cc
  test/capture_probe.h
  test/channel_handler_test.cc
  test/cursor_overlay_test.cc
  test/display_server_test.cc
  test/edid_test.cc
  test/fake_capture.h
  test/fake_portal.cc
  test/fake_portal.h
  test/fake_providers.h
  test/fake_screen_cast.h
  test/gst_audio_file_writer_test.cc
  test/gst_frame_converter_test.cc
  test/gst_image_encoder_test.cc
  test/gtk_image_clipboard_test.cc
  test/image_test_utils.h
  test/linux_recording_session_test.cc
  test/main_context_dispatcher_test.cc
  test/openh264_encoder_test.cc
  test/output_file_test.cc
  test/pulse_audio_test.cc
  test/region_capture_test.cc
  test/restore_token_store_test.cc
  test/screen_cast_capture_test.cc
  test/screen_cast_portal_test.cc
  test/screenshot_service_test.cc
  test/temp_dir.h
  test/unsupported_backend_test.cc
  test/video_test_utils.cc
  test/video_test_utils.h
  test/wayland_acceptance_test.cc
  test/wayland_capture_factory_test.cc
  test/x11_capture_test.cc
  test/x11_sessions.h
  test/x11_test_screen.h
  test/x11_test_window.h
  test/x11_window_test.cc
  ${PLUGIN_SOURCES}
)
apply_standard_settings(${TEST_RUNNER})
apply_plugin_settings(${TEST_RUNNER})
target_link_libraries(${TEST_RUNNER} PRIVATE gtest_main gmock)
target_link_options(${TEST_RUNNER} PRIVATE ${DSR_UNWINDER_LINK_OPTIONS})

# Enable automatic test discovery.
include(GoogleTest)
gtest_discover_tests(${TEST_RUNNER})

endif()  # include_${PROJECT_NAME}_tests
