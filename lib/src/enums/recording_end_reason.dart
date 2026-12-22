/// Why a recording ended.
enum RecordingEndReason {
  /// `DesktopScreenRecorder.stopRecording` was called.
  stopRequested,

  /// The recorded source went away, e.g. the window was closed or the
  /// monitor was disconnected. The file was finalized with everything
  /// recorded until then.
  sourceClosed;

  /// Parses a native name; unknown or missing names mean [stopRequested].
  static RecordingEndReason fromName(String? name) {
    for (final reason in values) {
      if (reason.name == name) return reason;
    }
    return stopRequested;
  }
}
