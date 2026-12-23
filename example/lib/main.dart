import 'dart:async';
import 'dart:io';

import 'package:desktop_screen_recorder/desktop_screen_recorder.dart';
import 'package:flutter/material.dart';

import 'audio_panel.dart';
import 'output_paths.dart';
import 'screenshot_panel.dart';
import 'source_picker.dart';

void main() {
  runApp(const MyApp());
}

class MyApp extends StatelessWidget {
  const MyApp({super.key});

  @override
  Widget build(BuildContext context) {
    return MaterialApp(
      title: 'Desktop Screen Recorder',
      theme: ThemeData(colorSchemeSeed: Colors.red, useMaterial3: true),
      home: const RecorderPage(),
    );
  }
}

class RecorderPage extends StatefulWidget {
  const RecorderPage({super.key});

  @override
  State<RecorderPage> createState() => _RecorderPageState();
}

class _RecorderPageState extends State<RecorderPage> {
  final _recorder = DesktopScreenRecorder();
  StreamSubscription<RecordingState>? _subscription;
  StreamSubscription<RecordingResult>? _finishedSubscription;

  RecordingState _state = RecordingState.idle;
  int _fps = 30;
  RecorderCapabilities? _capabilities; // null until loaded.
  List<Monitor> _monitors = const [];
  List<DesktopWindow> _windows = const [];
  CaptureSource? _source; // null until SourcePicker reports one.
  VideoResolution _resolution = VideoResolution.original;
  bool _showCursor = true;
  bool _showBorder = true;
  VideoQuality _quality = VideoQuality.medium;
  bool _hardwareEncoder = false;
  List<AudioDevice> _audioDevices = const [];
  AudioChoice _audio = const AudioChoice();
  String? _screenshotMessage;
  RecordingResult? _result;
  String? _error;

  @override
  void initState() {
    super.initState();
    _subscription = _recorder.states.listen(
      (state) => setState(() => _state = state),
      onError: (Object error) => setState(() => _error = '$error'),
    );
    _recorder.getState().then(
          (state) => mounted ? setState(() => _state = state) : null,
          onError: (Object error) => mounted ? setState(() => _error = '$error') : null,
        );
    // Every saved file, also when the recorded window was closed.
    _finishedSubscription = _recorder.finishedRecordings.listen(
      (result) => setState(() => _result = result),
    );
    _loadSources();
  }

  @override
  void dispose() {
    _subscription?.cancel();
    _finishedSubscription?.cancel();
    super.dispose();
  }

  Future<void> _loadSources() async {
    try {
      final capabilities = await _recorder.getCapabilities();
      final monitors = capabilities.monitors ? await _recorder.getMonitors() : <Monitor>[];
      final windows = capabilities.windows ? await _recorder.getWindows() : <DesktopWindow>[];
      final audioDevices =
          capabilities.audio ? await _recorder.getAudioDevices() : <AudioDevice>[];
      if (!mounted) return;
      setState(() {
        _capabilities = capabilities;
        _monitors = monitors;
        _windows = windows;
        _audioDevices = audioDevices;
      });
    } on RecorderException catch (e) {
      if (mounted) setState(() => _error = '$e');
    }
  }

  bool get _canEdit => _state == RecordingState.idle || _state == RecordingState.error;
  bool get _canStart => _canEdit && _source != null;
  bool get _isActive => _state == RecordingState.recording || _state == RecordingState.paused;

  Future<void> _start() async {
    setState(() {
      _error = null;
      _result = null;
    });
    final path = OutputPaths.video();
    try {
      await _recorder.startRecording(
        RecordingOptions(
          outputPath: path,
          fps: _fps,
          source: _source,
          showCursor: _showCursor,
          showBorder: _showBorder,
          quality: _quality,
          resolution: _resolution,
          hardwareEncoder: _hardwareEncoder,
          audio: _audio.toOptions(path),
        ),
      );
    } on RecorderException catch (e) {
      // Closing the dialog of the system is a choice, not a failure.
      if (e.code == RecorderErrorCode.selectionCancelled) return;
      setState(() => _error = '$e');
    }
  }

  Future<void> _stop() async {
    try {
      final result = await _recorder.stopRecording();
      setState(() => _result = result);
    } on RecorderException catch (e) {
      setState(() => _error = '$e');
    }
  }

  Future<void> _togglePause() async {
    try {
      if (_state == RecordingState.paused) {
        await _recorder.resumeRecording();
      } else {
        await _recorder.pauseRecording();
      }
    } on RecorderException catch (e) {
      setState(() => _error = '$e');
    }
  }

  Future<void> _takeScreenshot(ScreenshotChoice choice) async {
    setState(() {
      _error = null;
      _screenshotMessage = null;
    });
    try {
      final screenshot = await _recorder.takeScreenshot(ScreenshotOptions(
        destination: choice.toClipboard
            ? const ScreenshotDestination.clipboard()
            : ScreenshotDestination.file(
                OutputPaths.image(choice.format.extensions.first.substring(1))),
        source: _source!,
        format: choice.format,
        quality: choice.quality,
        showCursor: _showCursor,
        resolution: _resolution,
      ));
      final size = '${screenshot.width}x${screenshot.height}';
      setState(() => _screenshotMessage = screenshot.path == null
          ? 'Screenshot copied to the clipboard ($size)'
          : 'Screenshot saved: ${screenshot.path} ($size)');
    } on RecorderException catch (e) {
      setState(() => _error = '$e');
    }
  }

  static Future<void> _showInFolder(String path) => Platform.isWindows
      ? Process.run('explorer', ['/select,', path])
      : Platform.isMacOS
          ? Process.run('open', ['-R', path])
          : Process.run('xdg-open', [File(path).parent.path]);

  static String _resolutionLabel(VideoResolution resolution) => switch (resolution) {
        VideoResolution.original => 'Original',
        VideoResolution.p720 => '720p',
        VideoResolution.p1080 => '1080p',
        VideoResolution.p1440 => '1440p',
        VideoResolution.p2160 => '2160p',
      };

  @override
  Widget build(BuildContext context) {
    final result = _result;
    final capabilities = _capabilities;
    return Scaffold(
      appBar: AppBar(title: const Text('Desktop Screen Recorder')),
      body: SingleChildScrollView(
        padding: const EdgeInsets.all(24),
        child: Column(
          crossAxisAlignment: CrossAxisAlignment.start,
          children: [
            Text('State: ${_state.name}',
                key: const Key('state'), style: Theme.of(context).textTheme.headlineSmall),
            const SizedBox(height: 24),
            if (capabilities != null)
              SourcePicker(
                capabilities: capabilities,
                monitors: _monitors,
                windows: _windows,
                enabled: _canEdit,
                onChanged: (source) => setState(() => _source = source),
                onRefresh: _loadSources,
              ),
            const SizedBox(height: 24),
            Wrap(
              crossAxisAlignment: WrapCrossAlignment.center,
              children: [
                const Text('FPS: '),
                const SizedBox(width: 8),
                SegmentedButton<int>(
                  segments: [
                    for (final fps in RecordingOptions.supportedFps)
                      ButtonSegment(value: fps, label: Text('$fps')),
                  ],
                  selected: {_fps},
                  onSelectionChanged:
                      _canEdit ? (selection) => setState(() => _fps = selection.first) : null,
                ),
              ],
            ),
            const SizedBox(height: 16),
            Wrap(
              crossAxisAlignment: WrapCrossAlignment.center,
              children: [
                const Text('Quality: '),
                const SizedBox(width: 8),
                SegmentedButton<VideoQuality>(
                  key: const Key('quality'),
                  segments: [
                    for (final quality in VideoQuality.values)
                      ButtonSegment(value: quality, label: Text(quality.name)),
                  ],
                  selected: {_quality},
                  onSelectionChanged:
                      _canEdit ? (selection) => setState(() => _quality = selection.first) : null,
                ),
              ],
            ),
            const SizedBox(height: 16),
            Wrap(
              crossAxisAlignment: WrapCrossAlignment.center,
              children: [
                const Text('Max resolution: '),
                const SizedBox(width: 8),
                SegmentedButton<VideoResolution>(
                  key: const Key('resolution'),
                  segments: [
                    for (final resolution in VideoResolution.values)
                      ButtonSegment(value: resolution, label: Text(_resolutionLabel(resolution))),
                  ],
                  selected: {_resolution},
                  onSelectionChanged: _canEdit
                      ? (selection) => setState(() => _resolution = selection.first)
                      : null,
                ),
              ],
            ),
            const SizedBox(height: 16),
            SizedBox(
              width: 420,
              child: Column(
                children: [
                  SwitchListTile(
                    key: const Key('showCursor'),
                    title: const Text('Show mouse cursor'),
                    value: _showCursor,
                    onChanged: _canEdit ? (v) => setState(() => _showCursor = v) : null,
                  ),
                  SwitchListTile(
                    key: const Key('showBorder'),
                    title: const Text('Show yellow capture border'),
                    subtitle: const Text('Can be hidden on Windows 11 only'),
                    value: _showBorder,
                    onChanged: _canEdit ? (v) => setState(() => _showBorder = v) : null,
                  ),
                  SwitchListTile(
                    key: const Key('hardwareEncoder'),
                    title: const Text('Hardware encoder'),
                    subtitle: const Text('Less CPU; some GPU drivers leak handles'),
                    value: _hardwareEncoder,
                    onChanged: _canEdit ? (v) => setState(() => _hardwareEncoder = v) : null,
                  ),
                ],
              ),
            ),
            const SizedBox(height: 16),
            if (capabilities?.audio ?? false) ...[
              Text('Audio', style: Theme.of(context).textTheme.titleMedium),
              AudioPanel(
                value: _audio,
                devices: _audioDevices,
                enabled: _canEdit,
                onChanged: (audio) => setState(() => _audio = audio),
              ),
              const SizedBox(height: 16),
            ],
            Row(
              children: [
                FilledButton.icon(
                  key: const Key('start'),
                  onPressed: _canStart ? _start : null,
                  icon: const Icon(Icons.fiber_manual_record),
                  label: const Text('Start'),
                ),
                const SizedBox(width: 12),
                OutlinedButton.icon(
                  key: const Key('pause'),
                  onPressed: _isActive ? _togglePause : null,
                  icon: Icon(_state == RecordingState.paused ? Icons.play_arrow : Icons.pause),
                  label: Text(_state == RecordingState.paused ? 'Resume' : 'Pause'),
                ),
                const SizedBox(width: 12),
                OutlinedButton.icon(
                  key: const Key('stop'),
                  onPressed: _isActive ? _stop : null,
                  icon: const Icon(Icons.stop),
                  label: const Text('Stop'),
                ),
              ],
            ),
            const SizedBox(height: 24),
            if (result != null) ...[
              SelectableText('Saved: ${result.path}', key: const Key('result')),
              Text('Duration: ${result.duration}, size: ${result.width}x${result.height}'),
              if (result.encoder case final encoder?)
                Text('Encoder: ${describeEncoder(encoder)}', key: const Key('encoder')),
              if (result.audioPath != null)
                SelectableText('Audio: ${result.audioPath}', key: const Key('audioResult')),
              if (result.endReason == RecordingEndReason.sourceClosed)
                const Text('The recorded window or monitor went away; the file was saved.',
                    key: Key('sourceClosed')),
              const SizedBox(height: 8),
              TextButton.icon(
                onPressed: () => _showInFolder(result.path),
                icon: const Icon(Icons.folder_open),
                label: const Text('Show in folder'),
              ),
            ],
            if (capabilities?.screenshots ?? false) ...[
              const SizedBox(height: 24),
              const Divider(),
              Text('Screenshot', style: Theme.of(context).textTheme.titleMedium),
              const SizedBox(height: 8),
              ScreenshotPanel(enabled: _canStart, onTake: _takeScreenshot),
            ],
            if (_screenshotMessage != null) ...[
              const SizedBox(height: 8),
              SelectableText(_screenshotMessage!, key: const Key('screenshotResult')),
            ],
            const SizedBox(height: 16),
            if (_error != null)
              SelectableText(_error!,
                  key: const Key('error'),
                  style: TextStyle(color: Theme.of(context).colorScheme.error)),
          ],
        ),
      ),
    );
  }
}

/// How the example shows which H.264 encoder a recording used, e.g.
/// `hardware (NVIDIA H.264 Encoder MFT)`.
String describeEncoder(VideoEncoderInfo encoder) {
  final kind = encoder.isHardware ? 'hardware' : 'software';
  return encoder.name == null ? kind : '$kind (${encoder.name})';
}
