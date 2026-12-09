import 'package:material_ui/material_ui.dart';

import '../services/device_discovery.dart';
import '../state/app_scope.dart';
import '../widgets/app_widgets.dart';

class SettingsPage extends StatefulWidget {
  const SettingsPage({super.key});

  @override
  State<SettingsPage> createState() => _SettingsPageState();
}

class _SettingsPageState extends State<SettingsPage> {
  final TextEditingController _host = TextEditingController();
  final TextEditingController _port = TextEditingController(text: '80');
  bool _loaded = false;

  @override
  void didChangeDependencies() {
    super.didChangeDependencies();
    if (_loaded) return;
    final state = AppScope.of(context);
    if (state.host.isEmpty) return;
    _host.text = state.host;
    _port.text = state.port.toString();
    _loaded = true;
  }

  @override
  void dispose() {
    _host.dispose();
    _port.dispose();
    super.dispose();
  }

  @override
  Widget build(BuildContext context) {
    final state = AppScope.of(context);

    return ListView(
      padding: const EdgeInsets.fromLTRB(16, 12, 16, 24),
      children: [
        LinkBanner(state: state, onRefresh: state.refresh),
        Card(
          child: Padding(
            padding: const EdgeInsets.all(20),
            child: Column(
              crossAxisAlignment: CrossAxisAlignment.stretch,
              children: [
                const Text('Device connection', style: TextStyle(fontSize: 18, fontWeight: FontWeight.w700)),
                const SizedBox(height: 8),
                Text(
                  'The phone and the ESP32 must join the same Wi-Fi router. Internet access is not '
                  'needed. The device prints its IP address on the serial monitor (command "w").',
                  style: TextStyle(color: Colors.white.withValues(alpha: 0.62), height: 1.45),
                ),
                const SizedBox(height: 16),
                TextField(
                  controller: _host,
                  keyboardType: TextInputType.url,
                  autocorrect: false,
                  decoration: const InputDecoration(
                    labelText: 'Device IP or hostname',
                    hintText: '192.168.1.42',
                    prefixIcon: Icon(Icons.lan_outlined),
                    border: OutlineInputBorder(),
                  ),
                ),
                const SizedBox(height: 12),
                TextField(
                  controller: _port,
                  keyboardType: TextInputType.number,
                  decoration: const InputDecoration(
                    labelText: 'HTTP port',
                    hintText: '80',
                    prefixIcon: Icon(Icons.settings_ethernet),
                    border: OutlineInputBorder(),
                  ),
                ),
                const SizedBox(height: 14),
                FilledButton.icon(
                  onPressed: state.connectingOrBusy ? null : _save,
                  icon: const Icon(Icons.link),
                  label: const Text('Save and connect'),
                ),
                const SizedBox(height: 8),
                OutlinedButton.icon(
                  onPressed: state.discovering ? null : _scan,
                  icon: state.discovering
                      ? const SizedBox(
                          width: 16,
                          height: 16,
                          child: CircularProgressIndicator(strokeWidth: 2),
                        )
                      : const Icon(Icons.radar),
                  label: Text(state.discovering ? 'Scanning local network…' : 'Scan for device'),
                ),
              ],
            ),
          ),
        ),
        if (state.error != null) ...[
          const SizedBox(height: 14),
          Card(
            child: Padding(
              padding: const EdgeInsets.all(16),
              child: Row(
                crossAxisAlignment: CrossAxisAlignment.start,
                children: [
                  const Icon(Icons.error_outline, color: Color(0xFFFFC857)),
                  const SizedBox(width: 10),
                  Expanded(child: Text(state.error!, style: const TextStyle(height: 1.4))),
                ],
              ),
            ),
          ),
        ],
        if (state.discovered.isNotEmpty) ...[
          const SizedBox(height: 14),
          Card(
            child: Padding(
              padding: const EdgeInsets.all(18),
              child: Column(
                crossAxisAlignment: CrossAxisAlignment.start,
                children: [
                  const Text('Devices found', style: TextStyle(fontWeight: FontWeight.w700)),
                  const SizedBox(height: 8),
                  ...state.discovered.map(
                    (device) => _DiscoveredTile(
                      device: device,
                      onUse: () => _use(device),
                    ),
                  ),
                ],
              ),
            ),
          ),
        ],
        const SizedBox(height: 14),
        Card(
          child: Padding(
            padding: const EdgeInsets.all(18),
            child: Column(
              crossAxisAlignment: CrossAxisAlignment.start,
              children: [
                const Text('Troubleshooting', style: TextStyle(fontWeight: FontWeight.w700)),
                const SizedBox(height: 10),
                const _Tip('No device found',
                    'Confirm both devices are on the same SSID. Disable AP/client isolation on the router.'),
                const _Tip('Connection refused',
                    'The device may still be joining Wi-Fi. Wait a few seconds and refresh; the serial monitor prints the IP.'),
                const _Tip('Wrong network',
                    'If the ESP32 was flashed with different router credentials, update common/network_secrets.h and reflash.'),
              ],
            ),
          ),
        ),
      ],
    );
  }

  Future<void> _save() async {
    final state = AppScope.of(context);
    final port = int.tryParse(_port.text.trim());
    if (port == null || port <= 0 || port > 65535) {
      _show('Enter a valid port between 1 and 65535.');
      return;
    }

    final ok = await state.saveEndpoint(_host.text, port);
    if (!mounted) return;
    _show(ok ? 'Connected to the device.' : 'Could not reach the device.');
  }

  Future<void> _scan() async {
    final state = AppScope.of(context);
    await state.discover();
    if (!mounted) return;
    if (state.discovered.isNotEmpty) {
      final first = state.discovered.first;
      _host.text = first.host;
      _port.text = first.port.toString();
      _show('Found ${first.name} at ${first.host}:${first.port}. Tap "Save and connect".');
    } else if (state.error != null) {
      _show(state.error!);
    }
  }

  void _use(DiscoveredDevice device) {
    _host.text = device.host;
    _port.text = device.port.toString();
  }

  void _show(String message) {
    ScaffoldMessenger.of(context).showSnackBar(SnackBar(content: Text(message)));
  }
}

class _DiscoveredTile extends StatelessWidget {
  const _DiscoveredTile({required this.device, required this.onUse});

  final DiscoveredDevice device;
  final VoidCallback onUse;

  @override
  Widget build(BuildContext context) {
    return Padding(
      padding: const EdgeInsets.symmetric(vertical: 4),
      child: Row(
        children: [
          const Icon(Icons.devices_other, size: 20),
          const SizedBox(width: 10),
          Expanded(
            child: Column(
              crossAxisAlignment: CrossAxisAlignment.start,
              children: [
                Text(device.name, style: const TextStyle(fontWeight: FontWeight.w600)),
                Text(
                  '${device.host}:${device.port}',
                  style: TextStyle(color: Colors.white.withValues(alpha: 0.5), fontSize: 12),
                ),
              ],
            ),
          ),
          TextButton(onPressed: onUse, child: const Text('Use')),
        ],
      ),
    );
  }
}

class _Tip extends StatelessWidget {
  const _Tip(this.title, this.body);

  final String title;
  final String body;

  @override
  Widget build(BuildContext context) {
    return Padding(
      padding: const EdgeInsets.only(bottom: 10),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          Text(title, style: const TextStyle(fontWeight: FontWeight.w600, fontSize: 13)),
          const SizedBox(height: 2),
          Text(
            body,
            style: TextStyle(color: Colors.white.withValues(alpha: 0.55), fontSize: 12, height: 1.4),
          ),
        ],
      ),
    );
  }
}
