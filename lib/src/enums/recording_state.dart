/// Lifecycle state of the screen recorder.
enum RecordingState {
  /// No recording is in progress.
  idle,

  /// Capture, encoder and output file are being initialized.
  starting,

  /// A recording session is active and frames are being processed.
  recording,

  /// The recording is paused: nothing is written until it is resumed, and the
  /// paused time is left out of the file.
  paused,

  /// Capture has stopped and the output file is being finalized.
  stopping,

  /// The last operation failed. Resources have been released and a new
  /// recording can be started.
  error;

  /// Parses the state name sent by the native side.
  ///
  /// Throws [FormatException] for an unknown name.
  static RecordingState fromName(String name) {
    for (final state in values) {
      if (state.name == name) return state;
    }
    throw FormatException('Unknown recording state: $name');
  }
}
