# The macOS plugin for CocoaPods. It builds the same files as the Swift package
# in desktop_screen_recorder/ (see Package.swift), as one pod.
Pod::Spec.new do |s|
  s.name             = 'desktop_screen_recorder'
  s.version          = '0.6.1'
  s.summary          = 'Screen recording and screenshots for Flutter desktop apps.'
  s.homepage         = 'https://github.com/Roman-Dzerkal/desktop_screen_recorder'
  s.license          = { :file => '../LICENSE' }
  s.author           = { 'Roman-Dzerkal' => 'https://github.com/Roman-Dzerkal' }
  s.source           = { :path => '.' }

  src = 'desktop_screen_recorder/Sources'
  # Only compiled files and the public header: the other headers are found
  # through the search paths below, so equal names in the parts cannot clash.
  s.source_files = [
    "#{src}/desktop_screen_recorder/**/*.mm",
    "#{src}/desktop_screen_recorder/include/desktop_screen_recorder/DesktopScreenRecorderPlugin.h",
    "#{src}/desktop_screen_recorder_core/**/*.{mm,cpp}",
    "#{src}/desktop_screen_recorder_webp/**/*.c",
  ]
  s.public_header_files =
    "#{src}/desktop_screen_recorder/include/desktop_screen_recorder/DesktopScreenRecorderPlugin.h"
  s.preserve_paths = "#{src}/**/*.h"
  s.resource_bundles = {
    'desktop_screen_recorder_privacy' => ["#{src}/desktop_screen_recorder/PrivacyInfo.xcprivacy"],
  }

  s.dependency 'FlutterMacOS'
  s.platform = :osx, '14.0'
  s.frameworks = 'AppKit', 'AVFoundation', 'CoreGraphics', 'CoreMedia', 'CoreVideo', 'ImageIO',
                 'ScreenCaptureKit', 'UniformTypeIdentifiers', 'VideoToolbox'
  s.library = 'c++'
  s.requires_arc = true
  s.pod_target_xcconfig = {
    'DEFINES_MODULE' => 'YES',
    # Objective-C++ does not link the modules it imports by itself.
    'OTHER_LDFLAGS' => '-framework FlutterMacOS',
    'CLANG_CXX_LANGUAGE_STANDARD' => 'c++20',
    'HEADER_SEARCH_PATHS' => [
      "#{src}/desktop_screen_recorder/include",
      "#{src}/desktop_screen_recorder_core/include",
      "#{src}/desktop_screen_recorder_core/common_include",
      "#{src}/desktop_screen_recorder_core/src",
      "#{src}/desktop_screen_recorder_webp/include",
      "#{src}/desktop_screen_recorder_webp",
    ].map { |dir| "\"${PODS_TARGET_SRCROOT}/#{dir}\"" }.join(' '),
  }
end
