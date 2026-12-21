import 'dart:async';
import 'dart:io';

import 'package:desktop_screen_recorder/desktop_screen_recorder.dart';
import 'package:flutter/material.dart';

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

  RecordingState _state = RecordingState.idle;
  int _fps = 30;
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
  }

  @override
  void dispose() {
    _subscription?.cancel();
    super.dispose();
  }

  bool get _canStart => _state == RecordingState.idle || _state == RecordingState.error;

  Future<void> _start() async {
    setState(() {
      _error = null;
      _result = null;
    });
    try {
      await _recorder.startRecording(RecordingOptions(outputPath: _newOutputPath(), fps: _fps));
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
      body: Padding(
        padding: const EdgeInsets.all(24),
        child: Column(
          crossAxisAlignment: CrossAxisAlignment.start,
          children: [
            Text('State: ${_state.name}',
                key: const Key('state'), style: Theme.of(context).textTheme.headlineSmall),
            const SizedBox(height: 24),
            Row(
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
                      _canStart ? (selection) => setState(() => _fps = selection.first) : null,
                ),
              ],
            ),
            const SizedBox(height: 24),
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
