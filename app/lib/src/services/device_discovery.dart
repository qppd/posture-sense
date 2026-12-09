import 'dart:async';
import 'dart:convert';
import 'dart:io';

/// A device that announced itself on the LAN discovery port.
class DiscoveredDevice {
  const DiscoveredDevice({
    required this.name,
    required this.host,
    required this.port,
  });

  final String name;
  final String host;
  final int port;

  String get endpoint => 'http://$host:$port';
}

/// Listens for the ESP32 UDP beacon. The firmware broadcasts every two seconds
/// on port 4210, so a short listen window is enough and no mDNS dependency is
/// required.
class DeviceDiscovery {
  static const int discoveryPort = 4210;

  static Future<List<DiscoveredDevice>> scan({
    Duration timeout = const Duration(seconds: 6),
  }) async {
    RawDatagramSocket? socket;
    try {
      socket = await RawDatagramSocket.bind(
        InternetAddress.anyIPv4,
        discoveryPort,
        reuseAddress: true,
      );
    } on SocketException {
      return const <DiscoveredDevice>[];
    }

    socket.broadcastEnabled = true;
    final found = <String, DiscoveredDevice>{};

    final subscription = socket.listen((event) {
      if (event != RawSocketEvent.read) return;
      final datagram = socket?.receive();
      if (datagram == null) return;

      try {
        final decoded = jsonDecode(utf8.decode(datagram.data));
        if (decoded is! Map<String, dynamic>) return;
        if (decoded['device'] != 'Posture Sense' && decoded['api'] == null) return;

        final ip = (decoded['ip'] ?? datagram.address.address).toString();
        final port = int.tryParse(decoded['port']?.toString() ?? '') ?? 80;
        if (ip.isEmpty) return;

        found[ip] = DiscoveredDevice(
          name: (decoded['hostname'] ?? 'Posture Sense').toString(),
          host: ip,
          port: port,
        );
      } on FormatException {
        // Ignore unrelated UDP traffic on the same port.
      }
    });

    await Future<void>.delayed(timeout);
    await subscription.cancel();
    socket.close();

    final devices = found.values.toList()
      ..sort((a, b) => a.name.toLowerCase().compareTo(b.name.toLowerCase()));
    return devices;
  }
}
