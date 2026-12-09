import 'package:material_ui/material_ui.dart';

import '../models/posture_reading.dart';
import '../state/app_scope.dart';
import '../state/app_state.dart';
import '../widgets/app_widgets.dart';

class CalibrationPage extends StatelessWidget {
  const CalibrationPage({super.key, required this.onOpenSettings});

  final VoidCallback onOpenSettings;

  @override
  Widget build(BuildContext context) {
    final state = AppScope.of(context);
    if (!state.configured) {
      return ListView(
        padding: const EdgeInsets.all(16),
        children: [SetupCard(onOpenSettings: onOpenSettings)],
      );
    }

    final reading = state.reading;
    return ListView(
      padding: const EdgeInsets.fromLTRB(16, 12, 16, 24),
      children: [
        LinkBanner(state: state, onRefresh: state.refresh),
        const _IntroCard(),
        const SizedBox(height: 14),
        if (reading != null) _LivePreview(reading: reading),
        if (reading != null) const SizedBox(height: 14),
        Card(
          child: Padding(
            padding: const EdgeInsets.all(20),
            child: Column(
              crossAxisAlignment: CrossAxisAlignment.stretch,
              children: [
                Row(
                  children: [
                    const Icon(Icons.tune),
                    const SizedBox(width: 10),
                    const Expanded(
                      child: Text(
                        'Capture neutral posture',
                        style: TextStyle(fontSize: 18, fontWeight: FontWeight.w700),
                      ),
                    ),
                    if (state.busy) const SizedBox(
                      width: 18,
                      height: 18,
                      child: CircularProgressIndicator(strokeWidth: 2),
                    ),
                  ],
                ),
                const SizedBox(height: 10),
                Text(
                  state.busy
                      ? 'Capturing sensor readings. Stand still and look straight ahead.'
                      : 'The device waits 3 seconds, then captures 120 readings over about '
                          '1.2 seconds (about 4.5 seconds in total). '
                          'Keep still during the whole capture.',
                  style: TextStyle(color: Colors.white.withValues(alpha: 0.62), height: 1.45),
                ),
                const SizedBox(height: 16),
                FilledButton.icon(
                  onPressed: state.busy ? null : () => _start(context, state),
                  icon: const Icon(Icons.center_focus_strong),
                  label: const Text('Start calibration'),
                ),
                const SizedBox(height: 10),
                OutlinedButton.icon(
                  onPressed: state.busy ? null : () => _erase(context, state),
                  icon: const Icon(Icons.delete_outline),
                  label: const Text('Erase stored baseline'),
                ),
              ],
            ),
          ),
        ),
        if (state.actionMessage != null) ...[
          const SizedBox(height: 14),
          Card(
            child: Padding(
              padding: const EdgeInsets.all(16),
              child: Row(
                crossAxisAlignment: CrossAxisAlignment.start,
                children: [
                  Icon(
                    state.lastActionSucceeded == true
                        ? Icons.check_circle_outline
                        : Icons.error_outline,
                    color: state.lastActionSucceeded == true
                        ? const Color(0xFF3DDC97)
                        : const Color(0xFFFF6B6B),
                  ),
                  const SizedBox(width: 10),
                  Expanded(child: Text(state.actionMessage!, style: const TextStyle(height: 1.4))),
                ],
              ),
            ),
          ),
        ],
        if (reading != null && reading.baselineValid) ...[
          const SizedBox(height: 14),
          Card(
            child: Padding(
              padding: const EdgeInsets.all(18),
              child: Column(
                crossAxisAlignment: CrossAxisAlignment.start,
                children: [
                  const Text('Stored baseline', style: TextStyle(fontWeight: FontWeight.w700)),
                  const SizedBox(height: 10),
                  Row(
                    children: [
                      Expanded(
                        child: MetricTile(
                          label: 'Baseline pitch',
                          value: reading.baselinePitch.toStringAsFixed(2),
                          unit: '°',
                        ),
                      ),
                      const SizedBox(width: 12),
                      Expanded(
                        child: MetricTile(
                          label: 'Baseline roll',
                          value: reading.baselineRoll.toStringAsFixed(2),
                          unit: '°',
                        ),
                      ),
                    ],
                  ),
                ],
              ),
            ),
          ),
        ],
      ],
    );
  }

  Future<void> _start(BuildContext context, AppState state) async {
    final confirmed = await showDialog<bool>(
      context: context,
      builder: (context) => AlertDialog(
        title: const Text('Calibrate neutral posture'),
        content: const Text(
          '1. Fit the device on your upper back.\n'
          '2. Sit or stand in the posture you want to treat as correct.\n'
          '3. Keep still and look straight ahead.\n\n'
          'The capture starts after 3 seconds.',
        ),
        actions: [
          TextButton(onPressed: () => Navigator.pop(context, false), child: const Text('Cancel')),
          FilledButton(onPressed: () => Navigator.pop(context, true), child: const Text('Start')),
        ],
      ),
    );
    if (confirmed != true || !context.mounted) return;

    final ok = await state.calibrate();
    if (!context.mounted) return;
    ScaffoldMessenger.of(context).showSnackBar(
      SnackBar(
        content: Text(state.actionMessage ?? (ok ? 'Calibration complete.' : 'Calibration failed.')),
        backgroundColor: ok ? const Color(0xFF1F6F4A) : const Color(0xFF7A2C2C),
      ),
    );
  }

  Future<void> _erase(BuildContext context, AppState state) async {
    final confirmed = await showDialog<bool>(
      context: context,
      builder: (context) => AlertDialog(
        title: const Text('Erase stored baseline?'),
        content: const Text(
          'The device will return to NEEDS_CALIBRATION until a new neutral posture is captured.',
        ),
        actions: [
          TextButton(onPressed: () => Navigator.pop(context, false), child: const Text('Cancel')),
          FilledButton.tonal(
            onPressed: () => Navigator.pop(context, true),
            child: const Text('Erase'),
          ),
        ],
      ),
    );
    if (confirmed != true || !context.mounted) return;

    final ok = await state.eraseCalibration();
    if (!context.mounted) return;
    ScaffoldMessenger.of(context).showSnackBar(
      SnackBar(
        content: Text(state.actionMessage ?? (ok ? 'Calibration erased.' : 'Erase failed.')),
        backgroundColor: ok ? const Color(0xFF1F6F4A) : const Color(0xFF7A2C2C),
      ),
    );
  }
}

class _IntroCard extends StatelessWidget {
  const _IntroCard();

  @override
  Widget build(BuildContext context) {
    return Card(
      child: Padding(
        padding: const EdgeInsets.all(20),
        child: Column(
          crossAxisAlignment: CrossAxisAlignment.start,
          children: [
            const Text('Why calibration is required', style: TextStyle(fontSize: 18, fontWeight: FontWeight.w700)),
            const SizedBox(height: 8),
            Text(
              'A single IMU cannot know what "upright" means for your body and mounting angle. '
              'The device records a neutral reference from live sensor readings and compares every '
              'later reading against it. Recalibrate after refitting the device.',
              style: TextStyle(color: Colors.white.withValues(alpha: 0.62), height: 1.5),
            ),
          ],
        ),
      ),
    );
  }
}

class _LivePreview extends StatelessWidget {
  const _LivePreview({required this.reading});

  final PostureReading reading;

  @override
  Widget build(BuildContext context) {
    return Card(
      child: Padding(
        padding: const EdgeInsets.all(18),
        child: Column(
          crossAxisAlignment: CrossAxisAlignment.start,
          children: [
            Row(
              children: [
                const Text('Live sensor preview', style: TextStyle(fontWeight: FontWeight.w700)),
                const Spacer(),
                Text(
                  reading.labelText,
                  style: TextStyle(color: readingAccent(reading), fontWeight: FontWeight.w600),
                ),
              ],
            ),
            const SizedBox(height: 12),
            Row(
              children: [
                Expanded(
                  child: MetricTile(
                    label: 'Pitch',
                    value: reading.pitch.toStringAsFixed(1),
                    unit: '°',
                  ),
                ),
                const SizedBox(width: 12),
                Expanded(
                  child: MetricTile(
                    label: 'Roll',
                    value: reading.roll.toStringAsFixed(1),
                    unit: '°',
                  ),
                ),
              ],
            ),
          ],
        ),
      ),
    );
  }
}
