import '../exceptions/recorder_exception.dart';
import '../models/audio_options.dart';
import '../models/recording_options.dart';
import 'capture_source_validator.dart';

/// Checks [RecordingOptions] before they reach the platform.
///
/// Throws [RecorderException] for the first invalid field. Checks that need
/// the OS are done by the platform.
void validateRecordingOptions(RecordingOptions options) {
  final path = options.outputPath;
  if (path.trim().isEmpty || fileExtension(path) != '.mp4') {
    throw RecorderException(
      RecorderErrorCode.invalidOutputPath,
      'Output path must be a non-empty path to an .mp4 file: "$path".',
    );
  }
  if (!RecordingOptions.supportedFps.contains(options.fps)) {
    throw RecorderException(
      RecorderErrorCode.invalidFps,
      'FPS ${options.fps} is not supported. '
      'Use one of ${RecordingOptions.supportedFps}.',
    );
  }
  validateCaptureSource(options.source);
  final audio = options.audio;
  if (audio != null) _validateAudio(audio, path);
}

void _validateAudio(AudioOptions audio, String videoPath) {
  if (!audio.systemAudio && audio.microphone == null) {
    throw const RecorderException(
      RecorderErrorCode.audioUnavailable,
      'AudioOptions must enable systemAudio or a microphone. '
      'Use audio: null for a silent video.',
    );
  }
  final deviceId = audio.microphone?.deviceId;
  if (deviceId != null && deviceId.trim().isEmpty) {
    throw const RecorderException(
      RecorderErrorCode.audioDeviceNotFound,
      'Microphone device id must not be empty. '
      'Use MicrophoneSource.defaultDevice() for the default microphone.',
    );
  }
  final audioPath = audio.separateAudioPath;
  if (audioPath == null) return;
  if (audioPath.trim().isEmpty ||
      !AudioOptions.separateAudioExtensions.contains(fileExtension(audioPath))) {
    throw RecorderException(
      RecorderErrorCode.invalidOutputPath,
      'Separate audio path must be a path to an .m4a or .wav file: "$audioPath".',
    );
  }
  if (audioPath.toLowerCase() == videoPath.toLowerCase()) {
    throw const RecorderException(
      RecorderErrorCode.invalidOutputPath,
      'The separate audio file must not be the video file.',
    );
  }
}
