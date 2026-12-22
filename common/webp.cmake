# libwebp encodes WebP screenshots: neither WIC nor GdkPixbuf has a WebP
# encoder that is always there. Its sources are compiled into a static library
# here instead of add_subdirectory(), so its install rules do not copy headers
# and libraries into the app bundle. The decoder (src/dec) is only linked into
# the tests.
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
