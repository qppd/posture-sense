import 'package:material_ui/material_ui.dart';

import 'src/screens/home_screen.dart';
import 'src/state/app_scope.dart';
import 'src/state/app_state.dart';

void main() {
  WidgetsFlutterBinding.ensureInitialized();
  runApp(const PostureSenseApp());
}

class PostureSenseApp extends StatefulWidget {
  const PostureSenseApp({super.key});

  @override
  State<PostureSenseApp> createState() => _PostureSenseAppState();
}

class _PostureSenseAppState extends State<PostureSenseApp> {
  late final AppState _state;

  @override
  void initState() {
    super.initState();
    _state = AppState();
    _state.initialize();
  }

  @override
  void dispose() {
    _state.dispose();
    super.dispose();
  }

  @override
  Widget build(BuildContext context) {
    return AppScope(
      state: _state,
      child: MaterialApp(
        title: 'Posture Sense',
        debugShowCheckedModeBanner: false,
        theme: ThemeData(
          useMaterial3: true,
          brightness: Brightness.dark,
          colorScheme: ColorScheme.fromSeed(
            seedColor: const Color(0xFF20C997),
            brightness: Brightness.dark,
          ),
          scaffoldBackgroundColor: const Color(0xFF0D1117),
          cardTheme: CardThemeData(
            color: const Color(0xFF161B22),
            elevation: 0,
            shape: RoundedRectangleBorder(
              borderRadius: BorderRadius.circular(20),
              side: const BorderSide(color: Color(0xFF262D36)),
            ),
          ),
        ),
        home: const HomeScreen(),
      ),
    );
  }
}
