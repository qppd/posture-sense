import 'dart:math' as math;

import 'package:material_ui/material_ui.dart';

import '../models/posture_reading.dart';
import '../state/app_state.dart';

Color readingAccent(PostureReading reading) {
  if (!reading.powered) return const Color(0xFF8B949E);
  if (!reading.imuConnected) return const Color(0xFFFF6B6B);
  if (reading.label == 'uncalibrated') return const Color(0xFF58A6FF);
  switch (reading.severity) {
    case 2:
    case 3:
      return const Color(0xFFFF6B6B);
    case 1:
      return const Color(0xFFFFC857);
    default:
      return const Color(0xFF3DDC97);
  }
}

IconData readingIcon(PostureReading reading) {
  if (!reading.powered) return Icons.power_settings_new;
  if (!reading.imuConnected) return Icons.sensors_off;
  if (reading.label == 'uncalibrated') return Icons.tune;
  switch (reading.severity) {
    case 2:
    case 3:
      return Icons.warning_amber_rounded;
    case 1:
      return Icons.info_outline;
    default:
      return Icons.check_circle_outline;
  }
}

String linkLabel(AppState state) {
  switch (state.status) {
    case LinkStatus.online:
      return 'Live';
    case LinkStatus.connecting:
      return 'Connecting';
    case LinkStatus.discovering:
      return 'Scanning';
    case LinkStatus.offline:
      return 'Offline';
    case LinkStatus.idle:
      return 'Not set up';
  }
}

Color linkColor(AppState state) {
  switch (state.status) {
    case LinkStatus.online:
      return const Color(0xFF3DDC97);
    case LinkStatus.connecting:
    case LinkStatus.discovering:
      return const Color(0xFFFFC857);
    case LinkStatus.offline:
      return const Color(0xFFFF6B6B);
    case LinkStatus.idle:
      return const Color(0xFF8B949E);
  }
}

class LinkBanner extends StatelessWidget {
  const LinkBanner({super.key, required this.state, this.onRefresh});

  final AppState state;
  final VoidCallback? onRefresh;

  @override
  Widget build(BuildContext context) {
    final color = linkColor(state);
    final detail = state.status == LinkStatus.online
        ? '${state.reading?.ip ?? state.host}  •  ${state.reading?.rssi ?? 0} dBm'
        : state.error ?? (state.configured ? state.endpoint : 'Choose the device in Settings');

    return Container(
      margin: const EdgeInsets.only(bottom: 14),
      padding: const EdgeInsets.symmetric(horizontal: 14, vertical: 12),
      decoration: BoxDecoration(
        color: color.withValues(alpha: 0.10),
        borderRadius: BorderRadius.circular(16),
        border: Border.all(color: color.withValues(alpha: 0.35)),
      ),
      child: Row(
        children: [
          Container(
            width: 10,
            height: 10,
            decoration: BoxDecoration(color: color, shape: BoxShape.circle),
          ),
          const SizedBox(width: 10),
          Expanded(
            child: Column(
              crossAxisAlignment: CrossAxisAlignment.start,
              children: [
                Text(
                  linkLabel(state),
                  style: TextStyle(color: color, fontWeight: FontWeight.w700),
                ),
                const SizedBox(height: 2),
                Text(
                  detail,
                  maxLines: 2,
                  overflow: TextOverflow.ellipsis,
                  style: TextStyle(color: Colors.white.withValues(alpha: 0.62), fontSize: 12),
                ),
              ],
            ),
          ),
          if (onRefresh != null)
            IconButton(
              tooltip: 'Refresh',
              onPressed: state.status == LinkStatus.connecting ? null : onRefresh,
              icon: const Icon(Icons.refresh),
            ),
        ],
      ),
    );
  }
}

class SetupCard extends StatelessWidget {
  const SetupCard({super.key, required this.onOpenSettings});

  final VoidCallback onOpenSettings;

  @override
  Widget build(BuildContext context) {
    return Card(
      child: Padding(
        padding: const EdgeInsets.all(22),
        child: Column(
          crossAxisAlignment: CrossAxisAlignment.start,
          children: [
            const Icon(Icons.wifi_tethering, size: 40),
            const SizedBox(height: 14),
            const Text('Connect your device', style: TextStyle(fontSize: 20, fontWeight: FontWeight.w700)),
            const SizedBox(height: 8),
            Text(
              'Power the Posture Sense device, join the phone and the device to the same '
              'Wi-Fi router, then find it on the local network. No internet connection is used.',
              style: TextStyle(color: Colors.white.withValues(alpha: 0.64), height: 1.45),
            ),
            const SizedBox(height: 18),
            FilledButton.icon(
              onPressed: onOpenSettings,
              icon: const Icon(Icons.settings_ethernet),
              label: const Text('Open connection settings'),
            ),
          ],
        ),
      ),
    );
  }
}

class ClassificationCard extends StatelessWidget {
  const ClassificationCard({super.key, required this.reading});

  final PostureReading reading;

  @override
  Widget build(BuildContext context) {
    final accent = readingAccent(reading);
    return Card(
      child: Padding(
        padding: const EdgeInsets.all(20),
        child: Column(
          crossAxisAlignment: CrossAxisAlignment.start,
          children: [
            Row(
              children: [
                Container(
                  padding: const EdgeInsets.all(10),
                  decoration: BoxDecoration(
                    color: accent.withValues(alpha: 0.14),
                    borderRadius: BorderRadius.circular(14),
                  ),
                  child: Icon(readingIcon(reading), color: accent, size: 28),
                ),
                const SizedBox(width: 14),
                Expanded(
                  child: Column(
                    crossAxisAlignment: CrossAxisAlignment.start,
                    children: [
                      Text(
                        reading.labelText,
                        style: const TextStyle(fontSize: 22, fontWeight: FontWeight.w800),
                      ),
                      const SizedBox(height: 2),
                      Text(
                        reading.detail,
                        style: TextStyle(color: Colors.white.withValues(alpha: 0.62), height: 1.35),
                      ),
                    ],
                  ),
                ),
              ],
            ),
            const SizedBox(height: 18),
            Row(
              children: [
                _BigValue(value: reading.deviation.toStringAsFixed(1), unit: '° deviation', color: accent),
                const Spacer(),
                Text(
                  '${reading.postureStateText} • ${reading.deviceStateText}',
                  style: TextStyle(color: Colors.white.withValues(alpha: 0.5), fontSize: 12),
                ),
              ],
            ),
          ],
        ),
      ),
    );
  }
}

class _BigValue extends StatelessWidget {
  const _BigValue({required this.value, required this.unit, required this.color});

  final String value;
  final String unit;
  final Color color;

  @override
  Widget build(BuildContext context) {
    return Row(
      crossAxisAlignment: CrossAxisAlignment.end,
      children: [
        Text(
          value,
          style: TextStyle(color: color, fontSize: 36, height: 1, fontWeight: FontWeight.w800),
        ),
        const SizedBox(width: 5),
        Padding(
          padding: const EdgeInsets.only(bottom: 4),
          child: Text(unit, style: TextStyle(color: Colors.white.withValues(alpha: 0.55))),
        ),
      ],
    );
  }
}

class MetricTile extends StatelessWidget {
  const MetricTile({
    super.key,
    required this.label,
    required this.value,
    this.unit = '',
    this.color,
  });

  final String label;
  final String value;
  final String unit;
  final Color? color;

  @override
  Widget build(BuildContext context) {
    return Container(
      padding: const EdgeInsets.all(14),
      decoration: BoxDecoration(
        color: Colors.white.withValues(alpha: 0.035),
        borderRadius: BorderRadius.circular(16),
        border: Border.all(color: Colors.white.withValues(alpha: 0.06)),
      ),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          Text(label, style: TextStyle(color: Colors.white.withValues(alpha: 0.55), fontSize: 12)),
          const SizedBox(height: 6),
          Text.rich(
            TextSpan(
              text: value,
              style: TextStyle(
                color: color ?? Colors.white,
                fontSize: 20,
                fontWeight: FontWeight.w700,
              ),
              children: [
                if (unit.isNotEmpty)
                  TextSpan(
                    text: ' $unit',
                    style: TextStyle(
                      fontSize: 12,
                      fontWeight: FontWeight.w500,
                      color: Colors.white.withValues(alpha: 0.45),
                    ),
                  ),
              ],
            ),
          ),
        ],
      ),
    );
  }
}

class HistoryCard extends StatelessWidget {
  const HistoryCard({super.key, required this.entries});

  final List<PostureLogEntry> entries;

  @override
  Widget build(BuildContext context) {
    final recent = entries.take(8).toList(growable: false);
    return Card(
      child: Padding(
        padding: const EdgeInsets.all(18),
        child: Column(
          crossAxisAlignment: CrossAxisAlignment.start,
          children: [
            const Text('Recent classifications', style: TextStyle(fontWeight: FontWeight.w700)),
            const SizedBox(height: 10),
            if (recent.isEmpty)
              Text(
                'Waiting for the first reading…',
                style: TextStyle(color: Colors.white.withValues(alpha: 0.5)),
              )
            else
              ...recent.map(
                (entry) => Padding(
                  padding: const EdgeInsets.symmetric(vertical: 5),
                  child: Row(
                    children: [
                      SizedBox(
                        width: 62,
                        child: Text(
                          _time(entry.time),
                          style: TextStyle(
                            color: Colors.white.withValues(alpha: 0.45),
                            fontSize: 12,
                            fontFeatures: const [FontFeature.tabularFigures()],
                          ),
                        ),
                      ),
                      Expanded(
                        child: Text(entry.labelText),
                      ),
                      Text(
                        '${entry.deviation.toStringAsFixed(1)}°',
                        style: TextStyle(color: _entryColor(entry.severity)),
                      ),
                    ],
                  ),
                ),
              ),
          ],
        ),
      ),
    );
  }

  static String _time(DateTime time) {
    String two(int value) => value.toString().padLeft(2, '0');
    return '${two(time.hour)}:${two(time.minute)}:${two(time.second)}';
  }

  static Color _entryColor(int severity) {
    switch (severity) {
      case 2:
      case 3:
        return const Color(0xFFFF6B6B);
      case 1:
        return const Color(0xFFFFC857);
      default:
        return const Color(0xFF3DDC97);
    }
  }
}

/// Small sparkline of the recent deviation trend, drawn without a chart package.
class DeviationSparkline extends StatelessWidget {
  const DeviationSparkline({super.key, required this.entries});

  final List<PostureLogEntry> entries;

  @override
  Widget build(BuildContext context) {
    final values = entries.take(40).map((entry) => entry.deviation).toList();
    if (values.length < 2) return const SizedBox.shrink();

    return SizedBox(
      height: 64,
      width: double.infinity,
      child: CustomPaint(
        painter: _SparklinePainter(values.reversed.toList(growable: false)),
      ),
    );
  }
}

class _SparklinePainter extends CustomPainter {
  _SparklinePainter(this.values);

  final List<double> values;

  @override
  void paint(Canvas canvas, Size size) {
    final minValue = values.reduce(math.min);
    final maxValue = values.reduce(math.max);
    final range = math.max(maxValue - minValue, 1.0).toDouble();

    final line = Paint()
      ..color = const Color(0xFF3DDC97)
      ..strokeWidth = 2
      ..style = PaintingStyle.stroke
      ..strokeCap = StrokeCap.round
      ..strokeJoin = StrokeJoin.round;

    final fill = Paint()
      ..shader = const LinearGradient(
        begin: Alignment.topCenter,
        end: Alignment.bottomCenter,
        colors: [Color(0x333DDC97), Color(0x003DDC97)],
      ).createShader(Offset.zero & size);

    final path = Path();
    for (var i = 0; i < values.length; i++) {
      final x = size.width * i / (values.length - 1);
      final y = size.height - ((values[i] - minValue) / range) * (size.height - 8) - 4;
      if (i == 0) {
        path.moveTo(x, y);
      } else {
        path.lineTo(x, y);
      }
    }

    final area = Path.from(path)
      ..lineTo(size.width, size.height)
      ..lineTo(0, size.height)
      ..close();

    canvas.drawPath(area, fill);
    canvas.drawPath(path, line);
  }

  @override
  bool shouldRepaint(covariant _SparklinePainter oldDelegate) {
    return oldDelegate.values != values;
  }
}
