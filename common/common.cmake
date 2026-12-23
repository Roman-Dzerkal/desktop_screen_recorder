# Platform-independent C++ shared by the Windows and Linux plugins.
#
# The code includes a few headers that each platform provides in its own src/
# directory: platform_types.h, media_clock.h, executor_thread.h and
# error_from_exception.h.
#
# Usage: include() this file, add ${DSR_COMMON_SOURCES} to the target and
# ${DSR_COMMON_INCLUDE_DIRS} to its include directories.
get_filename_component(DSR_COMMON_DIR "${CMAKE_CURRENT_LIST_DIR}" ABSOLUTE)

# The first one is for "src/..." and "test/..." includes.
set(DSR_COMMON_INCLUDE_DIRS "${DSR_COMMON_DIR}" "${DSR_COMMON_DIR}/src")

# Any new shared source file should be added here.
set(DSR_COMMON_SOURCES
  src/audio_device_provider.h
  src/audio_file_writer.h
  src/audio_mixer.cpp
  src/audio_mixer.h
  src/audio_recorder.cpp
  src/audio_recorder.h
  src/audio_sink.h
  src/audio_sink_fanout.h
  src/audio_source.h
  src/audio_timeline.cpp
  src/audio_timeline.h
  src/bgra_image.h
  src/bitrate_policy.cpp
  src/bitrate_policy.h
  src/capabilities.h
  src/capture_target.h
  src/clipboard.h
  src/encoder_info.h
  src/frame_grabber.h
  src/geometry.h
  src/image_encoder.h
  src/media_time.h
  src/pcm16.h
  src/recorder_controller.cpp
  src/recorder_controller.h
  src/recorder_error.h
  src/recording_session_interface.h
  src/resolution_policy.cpp
  src/resolution_policy.h
  src/screenshot.h
  src/serial_executor.cpp
  src/serial_executor.h
  src/ui_dispatcher.h
  src/webp_image_encoder.cpp
  src/webp_image_encoder.h
)
list(TRANSFORM DSR_COMMON_SOURCES PREPEND "${DSR_COMMON_DIR}/")

# Tests of the shared code; they need gtest and libwebp (webp.cmake).
set(DSR_COMMON_TEST_SOURCES
  test/audio_mixer_test.cpp
  test/audio_timeline_test.cpp
  test/bitrate_policy_test.cpp
  test/fake_audio_source.h
  test/fake_recording_session.h
  test/fake_screenshot.h
  test/recorder_controller_test.cpp
  test/resolution_policy_test.cpp
)
list(TRANSFORM DSR_COMMON_TEST_SOURCES PREPEND "${DSR_COMMON_DIR}/")
