import 'package:material_ui/material_ui.dart';
import 'package:race_presentation_protocol/race_session.dart';
import 'package:race_vector_prepare/race_vector_prepare.dart';

import 'game_screen.dart';

/// The game window as an app (race_viewer --game, stage G4).
class GameApp extends StatelessWidget {
  GameApp({
    super.key,
    required this.session,
    required this.glyphs,
    this.chooseSetup,
    this.hostExit,
    this.initialSpeed = 1,
    this.initialSeed,
    ValueNotifier<bool>? darkMode,
  }) : darkMode = darkMode ?? ValueNotifier<bool>(false);

  final GameSession session;
  final GlyphCatalog glyphs;
  final ChooseSetup? chooseSetup;
  final Future<int>? hostExit;
  final double initialSpeed;
  final int? initialSeed;
  final ValueNotifier<bool> darkMode;

  @override
  Widget build(BuildContext context) => ValueListenableBuilder<bool>(
    valueListenable: darkMode,
    builder: (context, dark, _) => MaterialApp(
      title: 'Гонка колесниц',
      debugShowCheckedModeBanner: false,
      themeMode: dark ? ThemeMode.dark : ThemeMode.light,
      theme: ThemeData(
        useMaterial3: true,
        colorSchemeSeed: const Color(0xFFB07D14),
      ),
      darkTheme: ThemeData(
        useMaterial3: true,
        brightness: Brightness.dark,
        colorSchemeSeed: const Color(0xFFB07D14),
      ),
      home: GameScreen(
        session: session,
        glyphs: glyphs,
        darkMode: darkMode,
        chooseSetup: chooseSetup,
        hostExit: hostExit,
        initialSpeed: initialSpeed,
        initialSeed: initialSeed,
      ),
    ),
  );
}
