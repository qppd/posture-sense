import 'package:material_ui/material_ui.dart';

import '../state/app_scope.dart';
import '../state/app_state.dart';
import '../widgets/app_widgets.dart';
import 'calibration_page.dart';
import 'dashboard_page.dart';
import 'settings_page.dart';

class HomeScreen extends StatefulWidget {
  const HomeScreen({super.key});

  @override
  State<HomeScreen> createState() => _HomeScreenState();
}

class _HomeScreenState extends State<HomeScreen> {
  int _index = 0;
  AppState? _state;
  bool _uncalibratedEpisode = false;

  @override
  void didChangeDependencies() {
    super.didChangeDependencies();
    final state = AppScope.of(context);
    if (identical(state, _state)) return;
    _state?.removeListener(_handleStateChange);
    _state = state..addListener(_handleStateChange);
  }

  /// Sends the user to the Calibrate tab once per uncalibrated episode: an
  /// uncalibrated device cannot produce a meaningful classification.
  void _handleStateChange() {
    final uncalibrated = _state?.reading?.needsCalibration ?? false;
    if (uncalibrated && !_uncalibratedEpisode && _index != 1) {
      setState(() => _index = 1);
    }
    _uncalibratedEpisode = uncalibrated;
  }

  @override
  void dispose() {
    _state?.removeListener(_handleStateChange);
    super.dispose();
  }

  @override
  Widget build(BuildContext context) {
    final state = AppScope.of(context);

    return Scaffold(
      appBar: AppBar(
        titleSpacing: 20,
        title: Column(
          crossAxisAlignment: CrossAxisAlignment.start,
          children: [
            const Text('Posture Sense', style: TextStyle(fontWeight: FontWeight.w800)),
            Text(
              state.configured ? state.endpoint.replaceFirst('http://', '') : 'Local Wi-Fi',
              style: TextStyle(color: Colors.white.withValues(alpha: 0.45), fontSize: 12),
            ),
          ],
        ),
        actions: [
          Padding(
            padding: const EdgeInsets.only(right: 8),
            child: Tooltip(
              message: linkLabel(state),
              child: Row(
                children: [
                  Container(
                    width: 9,
                    height: 9,
                    decoration: BoxDecoration(
                      color: linkColor(state),
                      shape: BoxShape.circle,
                      boxShadow: [
                        BoxShadow(color: linkColor(state).withValues(alpha: 0.5), blurRadius: 8),
                      ],
                    ),
                  ),
                  const SizedBox(width: 8),
                  Text(linkLabel(state), style: const TextStyle(fontSize: 12)),
                  const SizedBox(width: 4),
                ],
              ),
            ),
          ),
          IconButton(
            tooltip: 'Refresh reading',
            onPressed: state.configured ? state.refresh : null,
            icon: const Icon(Icons.refresh),
          ),
        ],
      ),
      body: IndexedStack(
        index: _index,
        children: [
          DashboardPage(
            onOpenCalibration: () => setState(() => _index = 1),
            onOpenSettings: () => setState(() => _index = 2),
          ),
          CalibrationPage(onOpenSettings: () => setState(() => _index = 2)),
          const SettingsPage(),
        ],
      ),
      bottomNavigationBar: NavigationBar(
        selectedIndex: _index,
        onDestinationSelected: (value) => setState(() => _index = value),
        destinations: const [
          NavigationDestination(icon: Icon(Icons.monitor_heart_outlined), label: 'Live'),
          NavigationDestination(icon: Icon(Icons.tune), label: 'Calibrate'),
          NavigationDestination(icon: Icon(Icons.wifi), label: 'Connect'),
        ],
      ),
    );
  }
}
