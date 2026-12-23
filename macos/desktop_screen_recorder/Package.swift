// swift-tools-version: 5.9
import PackageDescription

// The macOS plugin. Everything but the plugin class is in
// desktop_screen_recorder_core, which does not depend on Flutter and is also
// built by the native tests (macos/test). The shared C++ code in common/ is
// reached through generated files: see macos/tool/sync_common.sh. The podspec
// in macos/ builds the same files.
let package = Package(
  name: "desktop_screen_recorder",
  platforms: [.macOS("14.0")],
  products: [
    .library(name: "desktop-screen-recorder", targets: ["desktop_screen_recorder"])
  ],
  dependencies: [
    .package(name: "FlutterFramework", path: "../FlutterFramework")
  ],
  targets: [
    .target(
      name: "desktop_screen_recorder",
      dependencies: [
        "desktop_screen_recorder_core",
        .product(name: "FlutterFramework", package: "FlutterFramework"),
      ],
      resources: [.process("PrivacyInfo.xcprivacy")]),
    .target(
      name: "desktop_screen_recorder_core",
      dependencies: ["desktop_screen_recorder_webp"],
      cxxSettings: [
        .headerSearchPath("common_include"),
        .headerSearchPath("src"),
      ],
      linkerSettings: [
        .linkedFramework("AppKit"),
        .linkedFramework("AVFoundation"),
        .linkedFramework("CoreGraphics"),
        .linkedFramework("CoreMedia"),
        .linkedFramework("CoreVideo"),
        .linkedFramework("ImageIO"),
        .linkedFramework("ScreenCaptureKit"),
        .linkedFramework("UniformTypeIdentifiers"),
        .linkedFramework("VideoToolbox"),
      ]),
    // libwebp 1.5.0 (BSD), the parts that encode WebP; see its README.md.
    .target(
      name: "desktop_screen_recorder_webp",
      exclude: ["COPYING", "README.md"],
      cSettings: [.headerSearchPath(".")]),
  ],
  cxxLanguageStandard: .cxx20)
