# Stage 1 experiments for the macOS backend. Standalone: not part of the
# plugin or of its tests.
#
#   cmake -S macos/test/spikes -B build/macos-spikes -G Ninja
#   cmake --build build/macos-spikes
#
# They capture the screen, so the app that starts them (Terminal, VS Code)
# needs the Screen Recording permission.
cmake_minimum_required(VERSION 3.18)
set(CMAKE_OSX_DEPLOYMENT_TARGET 14.0 CACHE STRING "")
project(desktop_screen_recorder_macos_spikes LANGUAGES CXX OBJCXX)

set(SPIKE_FRAMEWORKS
  "-framework AppKit" "-framework AVFoundation" "-framework CoreAudio"
  "-framework CoreMedia" "-framework CoreVideo" "-framework ScreenCaptureKit"
  "-framework VideoToolbox")

foreach(spike audio_spike capture_encode_spike color_spike window_events_spike
    window_list_spike)
  add_executable(${spike} ${spike}.mm)
  target_compile_features(${spike} PRIVATE cxx_std_20)
  target_compile_options(${spike} PRIVATE -Wall -Werror -fobjc-arc)
  target_link_libraries(${spike} PRIVATE ${SPIKE_FRAMEWORKS})
endforeach()

# An app bundle, so that it gets its own Screen Recording permission. Signed
# ad hoc unless DSR_SPIKE_SIGN_IDENTITY names a certificate (for example
# "Apple Development"): an ad hoc signature changes with every build, and the
# permission with it.
add_executable(tcc_spike MACOSX_BUNDLE tcc_spike.mm)
set_target_properties(tcc_spike PROPERTIES
  MACOSX_BUNDLE_GUI_IDENTIFIER dev.desktop-screen-recorder.tcc-spike
  MACOSX_BUNDLE_BUNDLE_NAME tcc_spike)
target_compile_features(tcc_spike PRIVATE cxx_std_20)
target_compile_options(tcc_spike PRIVATE -Wall -Werror -fobjc-arc)
target_link_libraries(tcc_spike PRIVATE ${SPIKE_FRAMEWORKS})
set(DSR_SPIKE_SIGN_IDENTITY "$ENV{DSR_SPIKE_SIGN_IDENTITY}")
if(NOT DSR_SPIKE_SIGN_IDENTITY)
  set(DSR_SPIKE_SIGN_IDENTITY "-")
endif()
add_custom_command(TARGET tcc_spike POST_BUILD
  COMMAND codesign --force --sign "${DSR_SPIKE_SIGN_IDENTITY}" "$<TARGET_BUNDLE_DIR:tcc_spike>")
