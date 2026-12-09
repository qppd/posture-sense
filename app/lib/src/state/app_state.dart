import 'dart:async';

import 'package:flutter/foundation.dart';
import 'package:shared_preferences/shared_preferences.dart';

import '../models/posture_reading.dart';
import '../services/device_discovery.dart';
import '../services/posture_api.dart';

enum LinkStatus { idle, discovering, connecting, online, offline }

/// Application state shared by the dashboard, calibration and settings pages.
class AppState extends ChangeNotifier {
  static const String _hostKey = 'device_host';
  static const String _portKey = 'device_port';

  final PostureApi _api = PostureApi();
  final List<PostureLogEntry> history = <PostureLogEntry>[];

  SharedPreferences? _prefs;
  Timer? _pollTimer;
  bool _polling = false;
  bool _disposed = false;
  int _lastSequence = -1;

  String host = '';
  int port = 80;
  LinkStatus status = LinkStatus.idle;
  PostureReading? reading;
  String? error;
  String? actionMessage;
  bool? lastActionSucceeded;
  bool busy = false;
  bool discovering = false;
  List<DiscoveredDevice> discovered = const <DiscoveredDevice>[];

  bool get configured => host.isNotEmpty;

  bool get connectingOrBusy => busy || status == LinkStatus.connecting;

  String get endpoint => configured ? 'http://$host:$port' : '';

  Future<void> initialize() async {
    final prefs = await SharedPreferences.getInstance();
    if (_disposed) return;
    _prefs = prefs;
    host = _normalizeHost(_prefs?.getString(_hostKey) ?? '');
    port = _prefs?.getInt(_portKey) ?? 80;

    if (host.isNotEmpty) {
      status = LinkStatus.connecting;
      _notify();
      _startPolling();
      await refresh();
    } else {
      _notify();
    }
  }

  Future<void> refresh() => _poll();

  Future<void> discover() async {
    discovering = true;
    status = LinkStatus.discovering;
    error = null;
    _notify();

    try {
      discovered = await DeviceDiscovery.scan();
      if (discovered.isEmpty) {
        error = 'No Posture Sense device found. Check that the ESP32 is powered, '
            'joined to the same Wi-Fi, and that client isolation is disabled on the router.';
      }
      status = configured ? LinkStatus.offline : LinkStatus.idle;
    } finally {
      discovering = false;
      _notify();
    }
  }

  Future<bool> saveEndpoint(String rawHost, int rawPort) async {
    final normalized = _normalizeHost(rawHost);
    if (normalized.isEmpty) {
      error = 'Enter the IP address shown by the device (serial command "w").';
      _notify();
      return false;
    }

    host = normalized;
    port = rawPort > 0 && rawPort <= 65535 ? rawPort : 80;
    final pasted = Uri.tryParse(rawHost.trim());
    if (pasted != null && pasted.hasPort) port = pasted.port;
    _lastSequence = -1;
    reading = null;
    history.clear();
    error = null;
    actionMessage = null;
    status = LinkStatus.connecting;

    await _prefs?.setString(_hostKey, host);
    await _prefs?.setInt(_portKey, port);

    _startPolling();
    _notify();
    await refresh();
    return status == LinkStatus.online;
  }

  Future<bool> calibrate() async {
    return _runAction('/api/calibrate', timeout: const Duration(seconds: 30));
  }

  Future<bool> eraseCalibration() async {
    return _runAction('/api/calibration/erase', timeout: const Duration(seconds: 8));
  }

  Future<bool> testHaptics() async {
    return _runAction('/api/haptics/test', timeout: const Duration(seconds: 8));
  }

  Future<bool> _runAction(String path, {required Duration timeout}) async {
    if (host.isEmpty) return false;

    // Pause polling: the firmware handles one HTTP request at a time and a
    // blocking calibration must not compete with status polls.
    _pollTimer?.cancel();
    busy = true;
    actionMessage = null;
    lastActionSucceeded = null;
    _notify();

    var ok = false;
    try {
      final response = await _api.post(host, port, path, timeout: timeout);
      ok = response['ok'] == true;
      actionMessage = (response['message'] ?? (ok ? 'Done.' : 'The device rejected the request.'))
          .toString();
      lastActionSucceeded = ok;
    } on PostureApiException catch (exception) {
      actionMessage = exception.message;
      lastActionSucceeded = false;
    } finally {
      busy = false;
      _notify();
    }

    if (_disposed) return ok;
    await _poll();
    _startPolling();
    return ok;
  }

  Future<void> _poll() async {
    if (host.isEmpty || _polling || _disposed || busy) return;
    _polling = true;

    try {
      final json = await _api.get(host, port, '/api/reading');
      final next = PostureReading.fromJson(json);
      reading = next;
      error = null;
      status = LinkStatus.online;

      if (next.sequence != _lastSequence) {
        _lastSequence = next.sequence;
        history.insert(
          0,
          PostureLogEntry(
            time: DateTime.now(),
            label: next.label,
            deviation: next.deviation,
            severity: next.severity,
          ),
        );
        if (history.length > 80) history.removeLast();
      }
    } on PostureApiException catch (exception) {
      error = exception.message;
      status = LinkStatus.offline;
    } finally {
      _polling = false;
      _notify();
    }
  }

  void _startPolling() {
    if (_disposed) return;
    _pollTimer?.cancel();
    _pollTimer = Timer.periodic(const Duration(milliseconds: 600), (_) => _poll());
  }

  String _normalizeHost(String input) {
    var text = input.trim();
    if (text.isEmpty) return '';

    if (text.contains('://')) {
      final uri = Uri.tryParse(text);
      if (uri != null && uri.host.isNotEmpty) {
        return uri.host;
      }
    }

    text = text.replaceFirst(RegExp(r'/+$'), '');
    return text.split('/').first;
  }

  void _notify() {
    if (!_disposed) notifyListeners();
  }

  @override
  void dispose() {
    _disposed = true;
    _pollTimer?.cancel();
    _api.close();
    super.dispose();
  }
}
