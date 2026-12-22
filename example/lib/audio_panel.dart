import 'package:desktop_screen_recorder/desktop_screen_recorder.dart';
import 'package:flutter/material.dart';

import 'output_paths.dart';

/// Whether the audio track is also saved to its own file, and in which format.
enum SeparateAudio { none, m4a, wav }

/// What audio the user chose to record.
@immutable
class AudioChoice {
  const AudioChoice({
    this.systemAudio = false,
    this.microphone = false,
    this.microphoneId,
    this.separate = SeparateAudio.none,
  });

  /// Record what the speakers play.
  final bool systemAudio;

  /// Record a microphone, mixed with the system audio.
  final bool microphone;

  /// The microphone to record; `null` for the default one.
  final String? microphoneId;

  final SeparateAudio separate;

  bool get hasAudio => systemAudio || microphone;

  AudioChoice copyWith({
    bool? systemAudio,
    bool? microphone,
    SeparateAudio? separate,
  }) =>
      AudioChoice(
        systemAudio: systemAudio ?? this.systemAudio,
        microphone: microphone ?? this.microphone,
        microphoneId: microphoneId,
        separate: separate ?? this.separate,
      );

  AudioChoice withMicrophoneId(String? id) => AudioChoice(
        systemAudio: systemAudio,
        microphone: microphone,
        microphoneId: id,
        separate: separate,
      );

  /// The options for a video saved to [videoPath], or `null` for no audio.
  /// A separate audio file gets the video's name with its own extension.
  AudioOptions? toOptions(String videoPath) {
    if (!hasAudio) return null;
    return AudioOptions(
      systemAudio: systemAudio,
      microphone: !microphone
          ? null
          : microphoneId == null
              ? const MicrophoneSource.defaultDevice()
              : MicrophoneSource.device(microphoneId!),
      separateAudioPath: switch (separate) {
        SeparateAudio.none => null,
        SeparateAudio.m4a => OutputPaths.withExtension(videoPath, 'm4a'),
        SeparateAudio.wav => OutputPaths.withExtension(videoPath, 'wav'),
      },
    );
  }
}

/// Lets the user choose the audio to record: system audio, a microphone and
/// an optional separate audio file.
class AudioPanel extends StatelessWidget {
  const AudioPanel({
    super.key,
    required this.value,
    required this.devices,
    required this.enabled,
    required this.onChanged,
  });

  final AudioChoice value;

  /// The microphones to choose from.
  final List<AudioDevice> devices;
  final bool enabled;
  final ValueChanged<AudioChoice> onChanged;

  @override
  Widget build(BuildContext context) {
    // Forget a microphone that was unplugged.
    final microphoneId =
        devices.any((d) => d.id == value.microphoneId) ? value.microphoneId : null;
    return SizedBox(
      width: 420,
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          SwitchListTile(
            key: const Key('systemAudio'),
            title: const Text('Record system audio'),
            subtitle: const Text('What the speakers play'),
            value: value.systemAudio,
            onChanged: enabled ? (v) => onChanged(value.copyWith(systemAudio: v)) : null,
          ),
          SwitchListTile(
            key: const Key('microphone'),
            title: const Text('Record a microphone'),
            subtitle: devices.isEmpty ? const Text('No microphone found') : null,
            value: value.microphone,
            onChanged: enabled && devices.isNotEmpty
                ? (v) => onChanged(value.copyWith(microphone: v))
                : null,
          ),
          if (value.microphone)
            Padding(
              padding: const EdgeInsets.symmetric(horizontal: 16),
              child: DropdownButton<String?>(
                key: const Key('microphoneDevice'),
                isExpanded: true,
                value: microphoneId,
                items: [
                  const DropdownMenuItem(value: null, child: Text('Default microphone')),
                  for (final device in devices)
                    DropdownMenuItem(
                      value: device.id,
                      child: Text(device.isDefault ? '${device.name} (default)' : device.name,
                          overflow: TextOverflow.ellipsis),
                    ),
                ],
                onChanged: enabled ? (id) => onChanged(value.withMicrophoneId(id)) : null,
              ),
            ),
          const SizedBox(height: 8),
          Padding(
            padding: const EdgeInsets.symmetric(horizontal: 16),
            child: Wrap(
              crossAxisAlignment: WrapCrossAlignment.center,
              children: [
                const Text('Also save audio to: '),
                const SizedBox(width: 8),
                SegmentedButton<SeparateAudio>(
                  key: const Key('separateAudio'),
                  segments: const [
                    ButtonSegment(value: SeparateAudio.none, label: Text('No file')),
                    ButtonSegment(value: SeparateAudio.m4a, label: Text('.m4a')),
                    ButtonSegment(value: SeparateAudio.wav, label: Text('.wav')),
                  ],
                  selected: {value.separate},
                  onSelectionChanged: enabled && value.hasAudio
                      ? (selection) => onChanged(value.copyWith(separate: selection.first))
                      : null,
                ),
              ],
            ),
          ),
        ],
      ),
    );
  }
}
