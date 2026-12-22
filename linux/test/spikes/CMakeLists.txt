# Stage 0 experiments for the Linux backend. Standalone: not part of the
# plugin or of its tests.
#
#   cmake -S linux/test/spikes -B build/spikes -G Ninja && cmake --build build/spikes
cmake_minimum_required(VERSION 3.14)
project(desktop_screen_recorder_spikes LANGUAGES CXX)

find_package(PkgConfig REQUIRED)
pkg_check_modules(SPIKE REQUIRED IMPORTED_TARGET
  gio-unix-2.0 gstreamer-1.0 gstreamer-app-1.0 gstreamer-video-1.0)

add_executable(portal_spike portal_spike.cc)
target_compile_features(portal_spike PRIVATE cxx_std_20)
target_compile_options(portal_spike PRIVATE -Wall -Werror)
target_link_libraries(portal_spike PRIVATE PkgConfig::SPIKE)

add_executable(audio_clock_spike audio_clock_spike.cc)
target_compile_features(audio_clock_spike PRIVATE cxx_std_20)
target_compile_options(audio_clock_spike PRIVATE -Wall -Werror)
target_link_libraries(audio_clock_spike PRIVATE PkgConfig::SPIKE)
