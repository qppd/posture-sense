import 'package:flutter_test/flutter_test.dart';
import 'package:posture_sense_app/src/models/posture_reading.dart';

void main() {
  test('parses a full reading from the device API', () {
    final reading = PostureReading.fromJson(const <String, dynamic>{
      'sequence': 42,
      'uptimeMs': 12000,
      'powered': true,
      'deviceState': 'RUNNING',
      'imu': {'connected': true, 'errors': 2},
      'calibrated': true,
      'pitch': 5.5,
      'roll': -2.25,
      'deviationPitch': 1.5,
      'deviationRoll': -0.5,
      'deviation': 1.58,
      'posture': {
        'state': 'GOOD',
        'label': 'upright',
        'severity': 0,
        'detail': 'Within the calibrated neutral zone.',
      },
      'timing': {'badDurationMs': 0, 'inCooldown': false, 'alerts': 3},
      'battery': {
        'volts': 3.92,
        'percent': 78,
        'status': 'OK',
        'low': false,
        'critical': false,
        'hapticsEnabled': true,
      },
      'baseline': {'valid': true, 'pitch': 4.0, 'roll': -1.75},
      'network': {'ip': '192.168.1.42', 'rssi': -51, 'hostname': 'posture-sense'},
    });

    expect(reading.sequence, 42);
    expect(reading.label, 'upright');
    expect(reading.labelText, 'Upright');
    expect(reading.deviation, 1.58);
    expect(reading.batteryPercent, 78);
    expect(reading.baselineValid, isTrue);
    expect(reading.ip, '192.168.1.42');
    expect(reading.needsCalibration, isFalse);
  });

  test('missing fields fall back safely', () {
    final reading = PostureReading.fromJson(const <String, dynamic>{});

    expect(reading.label, 'unknown');
    expect(reading.deviceState, 'UNKNOWN');
    expect(reading.imuConnected, isFalse);
    expect(reading.deviation, 0);
    expect(reading.batteryPercent, 0);
    expect(reading.rssi, -127);
    expect(reading.needsCalibration, isFalse);
  });

  test('uncalibrated running device asks for calibration', () {
    final reading = PostureReading.fromJson(const <String, dynamic>{
      'powered': true,
      'imu': {'connected': true},
      'calibrated': false,
      'posture': {'state': 'UNKNOWN', 'label': 'uncalibrated'},
    });

    expect(reading.needsCalibration, isTrue);
  });

  test('humanizes directional slouch labels', () {
    final reading = PostureReading.fromJson(const <String, dynamic>{
      'posture': {'label': 'slouching_forward'},
    });

    expect(reading.labelText, 'Slouching forward');
  });
}
