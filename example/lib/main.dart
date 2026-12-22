import 'dart:async';
import 'dart:io';

import 'package:desktop_screen_recorder/desktop_screen_recorder.dart';
import 'package:flutter/material.dart';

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
  List<Monitor> _monitors = const [];
  List<DesktopWindow> _windows = const [];
  CaptureSource? _source = const MonitorSource(); // null until a window is picked.
  VideoResolution _resolution = VideoResolution.original;
  bool _showCursor = true;
  bool _showBorder = true;
  VideoQuality _quality = VideoQuality.medium;
  bool _hardwareEncoder = false;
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
      final monitors = await _recorder.getMonitors();
      final windows = await _recorder.getWindows();
      if (!mounted) return;
      setState(() {
        _monitors = monitors;
        _windows = windows;
      });
    } on RecorderException catch (e) {
      if (mounted) setState(() => _error = '$e');
    }
  }

  bool get _canEdit => _state == RecordingState.idle || _state == RecordingState.error;
  bool get _canStart => _canEdit && _source != null;

  Future<void> _start() async {
    setState(() {
      _error = null;
      _result = null;
    });
    try {
      await _recorder.startRecording(
        RecordingOptions(
          outputPath: _newOutputPath(),
          fps: _fps,
          source: _source,
          showCursor: _showCursor,
          showBorder: _showBorder,
          quality: _quality,
          resolution: _resolution,
          hardwareEncoder: _hardwareEncoder,
        ),
      );
    } on RecorderException catch (e) {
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

  static String _resolutionLabel(VideoResolution resolution) => switch (resolution) {
        VideoResolution.original => 'Original',
        VideoResolution.p720 => '720p',
        VideoResolution.p1080 => '1080p',
        VideoResolution.p1440 => '1440p',
        VideoResolution.p2160 => '2160p',
      };

  /// `%USERPROFILE%\Videos\recording_<timestamp>.mp4`, or the temp directory.
  String _newOutputPath() {
    final videos = Directory('${Platform.environment['USERPROFILE']}\\Videos');
    final directory = videos.existsSync() ? videos : Directory.systemTemp;
    final timestamp = DateTime.now()
        .toIso8601String()
        .split('.')
        .first
        .replaceAll(RegExp(r'[-:]'), '')
        .replaceFirst('T', '_');
    return '${directory.path}\\recording_$timestamp.mp4';
  }

  @override
  Widget build(BuildContext context) {
    final result = _result;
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
            SourcePicker(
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
                  key: const Key('stop'),
                  onPressed: _state == RecordingState.recording ? _stop : null,
                  icon: const Icon(Icons.stop),
                  label: const Text('Stop'),
                ),
              ],
            ),
            const SizedBox(height: 24),
            if (result != null) ...[
              SelectableText('Saved: ${result.path}', key: const Key('result')),
              Text('Duration: ${result.duration}, size: ${result.width}x${result.height}'),
              if (result.endReason == RecordingEndReason.sourceClosed)
                const Text('The recorded window or monitor went away; the file was saved.',
                    key: Key('sourceClosed')),
              const SizedBox(height: 8),
              TextButton.icon(
                onPressed: () => Process.run('explorer', ['/select,', result.path]),
                icon: const Icon(Icons.folder_open),
                label: const Text('Show in Explorer'),
              ),
            ],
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
