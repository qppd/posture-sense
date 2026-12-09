import 'package:material_ui/material_ui.dart';

import '../models/posture_reading.dart';
import '../state/app_scope.dart';
import '../state/app_state.dart';
import '../widgets/app_widgets.dart';

class DashboardPage extends StatelessWidget {
  const DashboardPage({
    super.key,
    required this.onOpenCalibration,
    required this.onOpenSettings,
  });

  final VoidCallback onOpenCalibration;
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
    return RefreshIndicator(
      onRefresh: state.refresh,
      child: ListView(
        physics: const AlwaysScrollableScrollPhysics(),
        padding: const EdgeInsets.fromLTRB(16, 12, 16, 24),
        children: [
          LinkBanner(state: state, onRefresh: state.refresh),
          if (reading == null)
            _WaitingCard(state: state)
          else if (reading.needsCalibration) ...[
            _CalibrationRequiredCard(
              reading: reading,
              onOpenCalibration: onOpenCalibration,
            ),
          ] else ...[
            ClassificationCard(reading: reading),
            const SizedBox(height: 14),
            _MetricGrid(reading: reading),
            const SizedBox(height: 14),
            if (state.history.length >= 2)
              Card(
                child: Padding(
                  padding: const EdgeInsets.all(18),
                  child: Column(
                    crossAxisAlignment: CrossAxisAlignment.start,
                    children: [
                      Row(
                        children: [
                          const Text('Deviation trend', style: TextStyle(fontWeight: FontWeight.w700)),
                          const Spacer(),
                          Text(
                            '${state.history.length} samples',
                            style: TextStyle(color: Colors.white.withValues(alpha: 0.45), fontSize: 12),
                          ),
                        ],
                      ),
                      const SizedBox(height: 8),
                      DeviationSparkline(entries: state.history),
                    ],
                  ),
                ),
              ),
            const SizedBox(height: 14),
            _Actions(
              state: state,
              onOpenCalibration: onOpenCalibration,
            ),
            const SizedBox(height: 14),
            _BaselineCard(reading: reading),
            const SizedBox(height: 14),
            HistoryCard(entries: state.history),
          ],
        ],
      ),
    );
  }
}

class _MetricGrid extends StatelessWidget {
  const _MetricGrid({required this.reading});

  final PostureReading reading;

  @override
  Widget build(BuildContext context) {
    return LayoutBuilder(
      builder: (context, constraints) {
        final width = (constraints.maxWidth - 12) / 2;
        return Wrap(
          spacing: 12,
          runSpacing: 12,
          children: [
            SizedBox(
              width: width,
              child: MetricTile(label: 'Pitch', value: reading.pitch.toStringAsFixed(1), unit: '°'),
            ),
            SizedBox(
              width: width,
              child: MetricTile(label: 'Roll', value: reading.roll.toStringAsFixed(1), unit: '°'),
            ),
            SizedBox(
              width: width,
              child: MetricTile(
                label: 'Forward deviation',
                value: reading.deviationPitch.toStringAsFixed(1),
                unit: '°',
              ),
            ),
            SizedBox(
              width: width,
              child: MetricTile(
                label: 'Side deviation',
                value: reading.deviationRoll.toStringAsFixed(1),
                unit: '°',
              ),
            ),
            SizedBox(
              width: width,
              child: MetricTile(
                label: 'Battery',
                value: '${reading.batteryPercent}',
                unit: '% • ${reading.batteryVolts.toStringAsFixed(2)} V',
                color: reading.batteryCritical
                    ? const Color(0xFFFF6B6B)
                    : reading.batteryLow
                        ? const Color(0xFFFFC857)
                        : null,
              ),
            ),
            SizedBox(
              width: width,
              child: MetricTile(
                label: 'Wi-Fi signal',
                value: '${reading.rssi}',
                unit: 'dBm',
              ),
            ),
            SizedBox(
              width: width,
              child: MetricTile(
                label: 'Persistence',
                value: (reading.badDurationMs / 1000).toStringAsFixed(1),
                unit: 's',
              ),
            ),
            SizedBox(
              width: width,
              child: MetricTile(
                label: 'Alerts this session',
                value: '${reading.alerts}',
              ),
            ),
          ],
        );
      },
    );
  }
}

class _Actions extends StatelessWidget {
  const _Actions({required this.state, required this.onOpenCalibration});

  final AppState state;
  final VoidCallback onOpenCalibration;

  @override
  Widget build(BuildContext context) {
    return Card(
      child: Padding(
        padding: const EdgeInsets.all(18),
        child: Column(
          crossAxisAlignment: CrossAxisAlignment.start,
          children: [
            const Text('Quick actions', style: TextStyle(fontWeight: FontWeight.w700)),
            const SizedBox(height: 12),
            Row(
              children: [
                Expanded(
                  child: FilledButton.icon(
                    onPressed: state.busy ? null : onOpenCalibration,
                    icon: const Icon(Icons.center_focus_strong),
                    label: const Text('Calibrate'),
                  ),
                ),
                const SizedBox(width: 10),
                Expanded(
                  child: OutlinedButton.icon(
                    onPressed: state.busy ? null : () => state.testHaptics(),
                    icon: const Icon(Icons.vibration),
                    label: const Text('Test motor'),
                  ),
                ),
              ],
            ),
            if (state.actionMessage != null) ...[
              const SizedBox(height: 10),
              Text(
                state.actionMessage!,
                style: TextStyle(color: Colors.white.withValues(alpha: 0.65), fontSize: 12),
              ),
            ],
          ],
        ),
      ),
    );
  }
}

class _BaselineCard extends StatelessWidget {
  const _BaselineCard({required this.reading});

  final PostureReading reading;

  @override
  Widget build(BuildContext context) {
    final valid = reading.baselineValid;
    return Card(
      child: Padding(
        padding: const EdgeInsets.all(18),
        child: Row(
          children: [
            Icon(
              valid ? Icons.verified_outlined : Icons.error_outline,
              color: valid ? const Color(0xFF3DDC97) : const Color(0xFFFFC857),
            ),
            const SizedBox(width: 12),
            Expanded(
              child: Column(
                crossAxisAlignment: CrossAxisAlignment.start,
                children: [
                  Text(
                    valid ? 'Neutral baseline stored' : 'No neutral baseline',
                    style: const TextStyle(fontWeight: FontWeight.w700),
                  ),
                  const SizedBox(height: 2),
                  Text(
                    valid
                        ? 'Pitch ${reading.baselinePitch.toStringAsFixed(1)}°  •  '
                            'Roll ${reading.baselineRoll.toStringAsFixed(1)}°'
                        : 'Calibrate before relying on the classification.',
                    style: TextStyle(color: Colors.white.withValues(alpha: 0.55), fontSize: 12),
                  ),
                ],
              ),
            ),
          ],
        ),
      ),
    );
  }
}

/// Shown instead of the live dashboard while the device has no baseline: the
/// classification would be meaningless, so the only useful action is to
/// calibrate.
class _CalibrationRequiredCard extends StatelessWidget {
  const _CalibrationRequiredCard({required this.reading, required this.onOpenCalibration});

  final PostureReading reading;
  final VoidCallback onOpenCalibration;

  @override
  Widget build(BuildContext context) {
    return Card(
      child: Padding(
        padding: const EdgeInsets.all(22),
        child: Column(
          crossAxisAlignment: CrossAxisAlignment.start,
          children: [
            Row(
              children: [
                Container(
                  padding: const EdgeInsets.all(10),
                  decoration: BoxDecoration(
                    color: const Color(0xFF58A6FF).withValues(alpha: 0.14),
                    borderRadius: BorderRadius.circular(14),
                  ),
                  child: const Icon(Icons.tune, color: Color(0xFF58A6FF), size: 28),
                ),
                const SizedBox(width: 14),
                const Expanded(
                  child: Text(
                    'Calibration required',
                    style: TextStyle(fontSize: 22, fontWeight: FontWeight.w800),
                  ),
                ),
              ],
            ),
            const SizedBox(height: 14),
            Text(
              'The device has no neutral posture yet, so leaning and slouch labels are unavailable. '
              'Wear the sensor in your reference posture and capture a baseline before relying on '
              'the dashboard.',
              style: TextStyle(color: Colors.white.withValues(alpha: 0.64), height: 1.45),
            ),
            const SizedBox(height: 14),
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
            const SizedBox(height: 16),
            FilledButton.icon(
              onPressed: onOpenCalibration,
              icon: const Icon(Icons.center_focus_strong),
              label: const Text('Calibrate now'),
            ),
          ],
        ),
      ),
    );
  }
}

class _WaitingCard extends StatelessWidget {
  const _WaitingCard({required this.state});

  final AppState state;

  @override
  Widget build(BuildContext context) {
    return Card(
      child: Padding(
        padding: const EdgeInsets.all(24),
        child: Column(
          children: [
            const SizedBox(height: 8),
            const CircularProgressIndicator(),
            const SizedBox(height: 16),
            Text(
              state.status == LinkStatus.connecting ? 'Connecting to the device…' : 'Waiting for readings…',
              style: const TextStyle(fontWeight: FontWeight.w600),
            ),
            const SizedBox(height: 6),
            Text(
              state.error ?? 'The device must be powered and joined to the same Wi-Fi.',
              textAlign: TextAlign.center,
              style: TextStyle(color: Colors.white.withValues(alpha: 0.55), height: 1.4),
            ),
            const SizedBox(height: 12),
            TextButton.icon(
              onPressed: state.refresh,
              icon: const Icon(Icons.refresh),
              label: const Text('Retry'),
            ),
          ],
        ),
      ),
    );
  }
}
