# 🎥 Desktop Screen Recorder

**Native desktop screen recording for Flutter.**

An open-source Flutter plugin focused on bringing reliable, high-performance screen recording to desktop applications.

Built with a **Windows-first approach**, with the long-term goal of supporting Windows, macOS, and Linux through native platform implementations.

![Flutter](https://img.shields.io/badge/Flutter-Desktop-02569B?logo=flutter&logoColor=white)
![Dart](https://img.shields.io/badge/Dart-Plugin-0175C2?logo=dart&logoColor=white)
![Platform](https://img.shields.io/badge/Platform-Windows-blue)
![Status](https://img.shields.io/badge/Status-Work_in_Progress-orange)
![Contributions](https://img.shields.io/badge/Contributions-Welcome-brightgreen)

> 🚧 **Under active development**
>
> The package is currently in an early development stage. Screen recording functionality is being implemented and is not yet available in the published version.

## ✨ Vision

Screen recording should feel like a natural part of a Flutter desktop application — without requiring developers to build and maintain complex native recording pipelines themselves.

Desktop Screen Recorder aims to provide:

- 🎬 **Native screen capture** — powered by platform-specific APIs.
- ⚡ **Performance-focused recording** — designed to minimize unnecessary overhead.
- 📦 **MP4 output** — with H.264 video encoding.
- 🎛️ **Simple Flutter API** — start, stop, and configure recordings from Dart.
- 🖥️ **Cross-platform architecture** — Windows first, macOS and Linux planned.
- 🔓 **Open-source development** — transparent progress and community contributions.

## 🖥️ Platform Support

| Platform | Status |
|---|---|
| 🪟 Windows | 🚧 In development |
| 🍎 macOS | 📋 Planned |
| 🐧 Linux | 📋 Planned |

The initial implementation targets Windows using native technologies such as **Windows Graphics Capture**, **Direct3D 11**, and **Media Foundation**.

## 🗺️ Roadmap

### Phase 1 — Windows MVP

- [ ] Capture the primary display
- [ ] Encode video using H.264
- [ ] Save recordings as MP4
- [ ] Start and stop recording from Flutter
- [ ] Configurable frame rate
- [ ] Recording states and error handling
- [ ] Functional Flutter example application

### Phase 2 — Extended Recording Features

- [ ] Select a specific monitor
- [ ] Capture individual application windows
- [ ] Configure recording quality and resolution
- [ ] Improve performance and resource management
- [ ] Expand automated testing

### Phase 3 — Cross-Platform Support

- [ ] macOS implementation
- [ ] Linux implementation
- [ ] Unified cross-platform API

*The roadmap represents current development goals and may evolve.*

## 📦 Installation

The package is available on [pub.dev](https://pub.dev/packages/desktop_screen_recorder).

```bash
flutter pub add desktop_screen_recorder
```

**Note:** The current published version is an early plugin skeleton. The recording API will become available in a future release.

## 🛠️ Development

Clone the repository:

```bash
git clone https://github.com/Roman-Dzerkal/desktop_screen_recorder.git
cd desktop_screen_recorder
```

Install dependencies:

```bash
flutter pub get
```

Run the example application on Windows:

```bash
cd example
flutter run -d windows
```

For native Windows development, Visual Studio with C++ desktop development tools and a compatible Windows SDK are required.

## 🤝 Collaboration & Contributions

**I'm actively looking for developers who would like to collaborate on this project!**

Whether you're experienced with Flutter, Dart, C++, Windows APIs, video encoding, or desktop development, your ideas and contributions are welcome.

There are several ways to get involved:

- Contribute native platform implementations.
- Help design and improve the public Flutter API.
- Review code and suggest architectural improvements.
- Improve performance, stability, and testing.
- Report bugs, propose features, or improve documentation.

If you're interested in building this project together, feel free to [open an issue](https://github.com/Roman-Dzerkal/desktop_screen_recorder/issues) or start a discussion through the repository.

**Let's make desktop screen recording easier for Flutter developers. 🚀**

## ⭐ Support the Project

If you find this project interesting or useful, consider giving it a ⭐ on GitHub.

It helps other Flutter developers discover the project and supports its growth.

## 📄 License

See the repository's LICENSE file for licensing details.

---

**Built for the Flutter desktop community.**