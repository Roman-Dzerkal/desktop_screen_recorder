import 'package:desktop_screen_recorder/desktop_screen_recorder.dart';
import 'package:flutter/material.dart';
import 'package:flutter/services.dart';

enum _SourceKind {
  picker('System picker'),
  monitor('Monitor'),
  window('Window'),
  region('Region');

  const _SourceKind(this.label);
  final String label;
}

/// Lets the user choose what to record: a monitor, a window, a region of a
/// monitor or the dialog of the system, as far as the system supports them.
/// Reports every change to [SourcePicker.onChanged].
class SourcePicker extends StatefulWidget {
  const SourcePicker({
    super.key,
    required this.capabilities,
    required this.monitors,
    required this.windows,
    required this.enabled,
    required this.onChanged,
    required this.onRefresh,
  });

  final RecorderCapabilities capabilities;
  final List<Monitor> monitors;
  final List<DesktopWindow> windows;
  final bool enabled;

  /// Called with the new source, or `null` while the choice is incomplete
  /// (window mode without a window).
  final ValueChanged<CaptureSource?> onChanged;

  /// Reloads [monitors] and [windows].
  final VoidCallback onRefresh;

  @override
  State<SourcePicker> createState() => _SourcePickerState();
}

class _SourcePickerState extends State<SourcePicker> {
  late _SourceKind _kind = _kinds.first;
  bool _reuseSelection = false;
  String? _monitorId; // null = primary monitor.
  int? _windowId;
  final _x = TextEditingController(text: '0');
  final _y = TextEditingController(text: '0');
  final _width = TextEditingController(text: '1280');
  final _height = TextEditingController(text: '720');

  List<_SourceKind> get _kinds {
    final capabilities = widget.capabilities;
    return [
      if (capabilities.systemPicker) _SourceKind.picker,
      if (capabilities.monitors) _SourceKind.monitor,
      if (capabilities.windows) _SourceKind.window,
      if (capabilities.regions) _SourceKind.region,
    ];
  }

  @override
  void initState() {
    super.initState();
    WidgetsBinding.instance.addPostFrameCallback((_) => _notify());
  }

  @override
  void didUpdateWidget(SourcePicker oldWidget) {
    super.didUpdateWidget(oldWidget);
    // Forget selections whose monitor was disconnected or window closed.
    var changed = false;
    if (_monitorId != null && !widget.monitors.any((m) => m.id == _monitorId)) {
      _monitorId = null;
      changed = true;
    }
    if (_windowId != null && !widget.windows.any((w) => w.id == _windowId)) {
      _windowId = null;
      changed = true;
    }
    if (changed) WidgetsBinding.instance.addPostFrameCallback((_) => _notify());
  }

  @override
  void dispose() {
    for (final controller in [_x, _y, _width, _height]) {
      controller.dispose();
    }
    super.dispose();
  }

  /// The selected source, or `null` if a window must be picked first.
  CaptureSource? get _source => switch (_kind) {
        _SourceKind.picker => SystemPickerSource(reuseSelection: _reuseSelection),
        _SourceKind.monitor => MonitorSource(monitorId: _monitorId),
        _SourceKind.window => _windowId == null ? null : WindowSource(_windowId!),
        _SourceKind.region => RegionSource(
            monitorId: _monitorId,
            x: int.tryParse(_x.text) ?? 0,
            y: int.tryParse(_y.text) ?? 0,
            width: int.tryParse(_width.text) ?? 0,
            height: int.tryParse(_height.text) ?? 0,
          ),
      };

  void _notify() {
    if (mounted) widget.onChanged(_source);
  }

  void _update(VoidCallback change) {
    setState(change);
    _notify();
  }

  static String _monitorLabel(Monitor m) {
    final name = m.name.isEmpty ? m.id : '${m.name} (${m.id})';
    return '$name, ${m.width}x${m.height}${m.isPrimary ? ', primary' : ''}';
  }

  static String _windowLabel(DesktopWindow w) {
    final title = w.title.length > 50 ? '${w.title.substring(0, 50)}…' : w.title;
    final process = w.processName.isEmpty ? '' : ' — ${w.processName}';
    return '$title$process${w.isMinimized ? ' (minimized)' : ''}';
  }

  @override
  Widget build(BuildContext context) {
    final enabled = widget.enabled;
    return Column(
      crossAxisAlignment: CrossAxisAlignment.start,
      children: [
        Wrap(
          crossAxisAlignment: WrapCrossAlignment.center,
          children: [
            const Text('Source: '),
            const SizedBox(width: 8),
            SegmentedButton<_SourceKind>(
              key: const Key('sourceKind'),
              segments: [
                for (final kind in _kinds) ButtonSegment(value: kind, label: Text(kind.label)),
              ],
              selected: {_kind},
              onSelectionChanged:
                  enabled ? (selection) => _update(() => _kind = selection.first) : null,
            ),
            IconButton(
              tooltip: 'Refresh monitors and windows',
              onPressed: enabled ? widget.onRefresh : null,
              icon: const Icon(Icons.refresh),
            ),
          ],
        ),
        const SizedBox(height: 12),
        if (_kind == _SourceKind.picker)
          SizedBox(
            width: 420,
            child: SwitchListTile(
              key: const Key('reuseSelection'),
              title: const Text('Reuse the last selection'),
              subtitle: const Text('Asks only the first time'),
              value: _reuseSelection,
              onChanged: enabled ? (v) => _update(() => _reuseSelection = v) : null,
            ),
          ),
        if ((_kind == _SourceKind.monitor || _kind == _SourceKind.region) &&
            widget.capabilities.monitors)
          DropdownButton<String?>(
            key: const Key('monitor'),
            value: _monitorId,
            items: [
              const DropdownMenuItem(value: null, child: Text('Primary monitor')),
              for (final m in widget.monitors)
                DropdownMenuItem(value: m.id, child: Text(_monitorLabel(m))),
            ],
            onChanged: enabled ? (id) => _update(() => _monitorId = id) : null,
          ),
        if (_kind == _SourceKind.window)
          DropdownButton<int>(
            key: const Key('window'),
            value: _windowId,
            hint: const Text('Pick a window'),
            items: [
              for (final w in widget.windows)
                DropdownMenuItem(value: w.id, child: Text(_windowLabel(w))),
            ],
            onChanged: enabled ? (id) => _update(() => _windowId = id) : null,
          ),
        if (_kind == _SourceKind.region) ...[
          const SizedBox(height: 8),
          Row(
            children: [
              for (final (label, controller) in [
                ('x', _x),
                ('y', _y),
                ('width', _width),
                ('height', _height),
              ]) ...[
                SizedBox(
                  width: 90,
                  child: TextField(
                    key: Key('region_$label'),
                    controller: controller,
                    enabled: enabled,
                    decoration: InputDecoration(labelText: label, isDense: true),
                    keyboardType: TextInputType.number,
                    inputFormatters: [FilteringTextInputFormatter.digitsOnly],
                    onChanged: (_) => _notify(),
                  ),
                ),
                const SizedBox(width: 8),
              ],
            ],
          ),
          const SizedBox(height: 4),
          Text('Physical pixels from the monitor\'s top-left corner',
              style: Theme.of(context).textTheme.bodySmall),
        ],
      ],
    );
  }
}
