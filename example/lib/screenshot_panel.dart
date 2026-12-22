import 'package:desktop_screen_recorder/desktop_screen_recorder.dart';
import 'package:flutter/material.dart';

/// How to take a screenshot: the image format and quality, and whether it
/// goes to a file or the clipboard.
@immutable
class ScreenshotChoice {
  const ScreenshotChoice({
    required this.format,
    required this.quality,
    required this.toClipboard,
  });

  final ImageFormat format;

  /// 1..100; used by JPEG and WebP files.
  final int quality;
  final bool toClipboard;
}

/// Lets the user choose how to take a screenshot of the selected source and
/// take it with [onTake].
class ScreenshotPanel extends StatefulWidget {
  const ScreenshotPanel({super.key, required this.enabled, required this.onTake});

  final bool enabled;
  final ValueChanged<ScreenshotChoice> onTake;

  @override
  State<ScreenshotPanel> createState() => _ScreenshotPanelState();
}

class _ScreenshotPanelState extends State<ScreenshotPanel> {
  ImageFormat _format = ImageFormat.png;
  int _quality = 90;
  bool _toClipboard = false;

  @override
  Widget build(BuildContext context) {
    // The clipboard always gets a lossless image.
    final usesQuality = !_toClipboard && _format != ImageFormat.png;
    return Column(
      crossAxisAlignment: CrossAxisAlignment.start,
      children: [
        Wrap(
          spacing: 16,
          runSpacing: 8,
          crossAxisAlignment: WrapCrossAlignment.center,
          children: [
            SegmentedButton<bool>(
              key: const Key('screenshotDestination'),
              segments: const [
                ButtonSegment(value: false, label: Text('File'), icon: Icon(Icons.save)),
                ButtonSegment(
                    value: true, label: Text('Clipboard'), icon: Icon(Icons.content_paste)),
              ],
              selected: {_toClipboard},
              onSelectionChanged: (s) => setState(() => _toClipboard = s.first),
            ),
            SegmentedButton<ImageFormat>(
              key: const Key('imageFormat'),
              segments: [
                for (final format in ImageFormat.values)
                  ButtonSegment(value: format, label: Text(format.name.toUpperCase())),
              ],
              selected: {_format},
              onSelectionChanged:
                  _toClipboard ? null : (s) => setState(() => _format = s.first),
            ),
          ],
        ),
        SizedBox(
          width: 420,
          child: Row(
            children: [
              Text('Quality: $_quality'),
              Expanded(
                child: Slider(
                  key: const Key('imageQuality'),
                  min: 1,
                  max: 100,
                  value: _quality.toDouble(),
                  onChanged: usesQuality ? (v) => setState(() => _quality = v.round()) : null,
                ),
              ),
            ],
          ),
        ),
        FilledButton.tonalIcon(
          key: const Key('takeScreenshot'),
          onPressed: widget.enabled
              ? () => widget.onTake(ScreenshotChoice(
                    format: _format,
                    quality: _quality,
                    toClipboard: _toClipboard,
                  ))
              : null,
          icon: const Icon(Icons.photo_camera),
          label: const Text('Take screenshot'),
        ),
      ],
    );
  }
}
