/// One live reading from `GET /api/reading`.
class PostureReading {
  const PostureReading({
    required this.sequence,
    required this.uptimeMs,
    required this.powered,
    required this.deviceState,
    required this.imuConnected,
    required this.imuErrors,
    required this.calibrated,
    required this.pitch,
    required this.roll,
    required this.deviationPitch,
    required this.deviationRoll,
    required this.deviation,
    required this.postureState,
    required this.label,
    required this.detail,
    required this.severity,
    required this.badDurationMs,
    required this.inCooldown,
    required this.alerts,
    required this.batteryVolts,
    required this.batteryPercent,
    required this.batteryStatus,
    required this.batteryLow,
    required this.batteryCritical,
    required this.hapticsEnabled,
    required this.baselineValid,
    required this.baselinePitch,
    required this.baselineRoll,
    required this.ip,
    required this.rssi,
    required this.hostname,
  });

  factory PostureReading.fromJson(Map<String, dynamic> json) {
    final posture = _map(json['posture']);
    final timing = _map(json['timing']);
    final battery = _map(json['battery']);
    final baseline = _map(json['baseline']);
    final imu = _map(json['imu']);
    final network = _map(json['network']);

    return PostureReading(
      sequence: _int(json['sequence']),
      uptimeMs: _int(json['uptimeMs']),
      powered: _bool(json['powered'], fallback: true),
      deviceState: _string(json['deviceState'], 'UNKNOWN'),
      imuConnected: _bool(imu['connected']),
      imuErrors: _int(imu['errors']),
      calibrated: _bool(json['calibrated']),
      pitch: _double(json['pitch']),
      roll: _double(json['roll']),
      deviationPitch: _double(json['deviationPitch']),
      deviationRoll: _double(json['deviationRoll']),
      deviation: _double(json['deviation']),
      postureState: _string(posture['state'], 'UNKNOWN'),
      label: _string(posture['label'], 'unknown'),
      detail: _string(posture['detail'], ''),
      severity: _int(posture['severity']),
      badDurationMs: _int(timing['badDurationMs']),
      inCooldown: _bool(timing['inCooldown']),
      alerts: _int(timing['alerts']),
      batteryVolts: _double(battery['volts']),
      batteryPercent: _int(battery['percent']),
      batteryStatus: _string(battery['status'], 'UNKNOWN'),
      batteryLow: _bool(battery['low']),
      batteryCritical: _bool(battery['critical']),
      hapticsEnabled: _bool(battery['hapticsEnabled'], fallback: true),
      baselineValid: _bool(baseline['valid']),
      baselinePitch: _double(baseline['pitch']),
      baselineRoll: _double(baseline['roll']),
      ip: _string(network['ip'], ''),
      rssi: _int(network['rssi'], fallback: -127),
      hostname: _string(network['hostname'], ''),
    );
  }

  final int sequence;
  final int uptimeMs;
  final bool powered;
  final String deviceState;
  final bool imuConnected;
  final int imuErrors;
  final bool calibrated;

  final double pitch;
  final double roll;
  final double deviationPitch;
  final double deviationRoll;
  final double deviation;

  final String postureState;
  final String label;
  final String detail;
  final int severity;

  final int badDurationMs;
  final bool inCooldown;
  final int alerts;

  final double batteryVolts;
  final int batteryPercent;
  final String batteryStatus;
  final bool batteryLow;
  final bool batteryCritical;
  final bool hapticsEnabled;

  final bool baselineValid;
  final double baselinePitch;
  final double baselineRoll;

  final String ip;
  final int rssi;
  final String hostname;

  String get labelText => _humanize(label);

  String get deviceStateText => _humanize(deviceState);

  String get postureStateText => _humanize(postureState);

  bool get needsCalibration =>
      powered && imuConnected && (!calibrated || label == 'uncalibrated');
}

/// A classification captured into the on-screen history.
class PostureLogEntry {
  const PostureLogEntry({
    required this.time,
    required this.label,
    required this.deviation,
    required this.severity,
  });

  final DateTime time;
  final String label;
  final double deviation;
  final int severity;

  String get labelText => _humanize(label);
}

Map<String, dynamic> _map(dynamic value) {
  return value is Map<String, dynamic> ? value : <String, dynamic>{};
}

double _double(dynamic value) {
  if (value is num) return value.toDouble();
  return double.tryParse(value?.toString() ?? '') ?? 0;
}

int _int(dynamic value, {int fallback = 0}) {
  if (value is num) return value.toInt();
  return int.tryParse(value?.toString() ?? '') ?? fallback;
}

bool _bool(dynamic value, {bool fallback = false}) {
  if (value is bool) return value;
  if (value is num) return value != 0;
  if (value is String) {
    final text = value.toLowerCase();
    if (text == 'true' || text == '1') return true;
    if (text == 'false' || text == '0') return false;
  }
  return fallback;
}

String _string(dynamic value, String fallback) {
  final text = value?.toString();
  return text == null || text.isEmpty ? fallback : text;
}

String _humanize(String value) {
  if (value.isEmpty) return value;
  final text = value.replaceAll('_', ' ').toLowerCase();
  return '${text[0].toUpperCase()}${text.substring(1)}';
}
