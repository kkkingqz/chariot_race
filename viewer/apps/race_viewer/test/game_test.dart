// G4: the game window against a recorded race-session/1 transcript of the
// real host (test/data/game_transcript.jsonl, viewer/tool/
// record_game_transcript.py): four parts, steps, the player's decision,
// signals, the own chariot's hidden values, and a golden picture.
import 'dart:async';
import 'dart:convert';
import 'dart:io';

import 'package:material_ui/material_ui.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:race_presentation_protocol/race_session.dart';
import 'package:race_viewer/game/game_app.dart';
import 'package:race_viewer/game/quick_setup.dart';

import 'test_support.dart';

/// Answers each command with the recorded reply, checking that the window
/// sent the recorded command.
final class FakeHost {
  FakeHost() {
    for (final line in File(
      'test/data/game_transcript.jsonl',
    ).readAsLinesSync()) {
      final entry = jsonDecode(line) as Map<String, Object?>;
      _exchanges.add((
        entry['cmd'],
        (entry['reply']! as List<Object?>).cast<String>(),
      ));
    }
    final (_, hello) = _exchanges.removeAt(0);
    _emit(hello);
  }

  final _output = StreamController<List<int>>();
  final _exchanges = <(Object?, List<String>)>[];
  final sent = <Map<String, Object?>>[];
  final unexpected = <String>[];

  Stream<List<int>> get output => _output.stream;

  void send(String line) {
    final command = jsonDecode(line) as Map<String, Object?>;
    sent.add(command);
    if (_exchanges.isEmpty) {
      unexpected.add(line);
      return;
    }
    final (expected, reply) = _exchanges.removeAt(0);
    if (jsonEncode(expected) != jsonEncode(command)) {
      unexpected.add('$line (expected ${jsonEncode(expected)})');
      return;
    }
    scheduleMicrotask(() => _emit(reply));
  }

  void _emit(List<String> lines) =>
      _output.add(utf8.encode('${lines.join('\n')}\n'));

  Future<void> close() => _output.close();
}

void main() {
  final glyphs = loadArenaFromDesign();
  setUpAll(loadInter);

  Future<(FakeHost, GameSession)> open(WidgetTester tester) async {
    tester.view.physicalSize = const Size(1440, 900);
    tester.view.devicePixelRatio = 1;
    addTearDown(tester.view.reset);
    final host = FakeHost();
    final session = GameSession(output: host.output, send: host.send);
    await tester.pumpWidget(
      GameApp(
        session: session,
        glyphs: glyphs,
        chooseSetup: (roster, race) => quickSetup(roster, seed: 1),
      ),
    );
    await tester.pump();
    await tester.pump();
    return (host, session);
  }

  /// Lets the host answer and playback run to the newest snapshot.
  Future<void> settle(WidgetTester tester) async {
    for (var i = 0; i < 40; i++) {
      await tester.pump(const Duration(milliseconds: 100));
    }
  }

  testWidgets('starts the quick race and shows the four parts', (tester) async {
    final (host, session) = await open(tester);
    await settle(tester);
    expect(host.unexpected, isEmpty);
    expect(host.sent.first['cmd'], 'start');
    expect(session.status, GameStatus.ready);
    expect(find.byKey(const Key('participants')), findsOneWidget);
    expect(find.byKey(const Key('game-map')), findsOneWidget);
    expect(find.byKey(const Key('own-crew')), findsOneWidget);
    expect(find.byKey(const Key('game-log')), findsOneWidget);
    expect(find.byKey(const Key('game-step')), findsOneWidget);
    // Six crews, the player's first and marked.
    expect(find.byKey(const Key('participant-crew.cassius')), findsOneWidget);
    expect(find.textContaining('Кассий (вы)'), findsOneWidget);
    expect(find.text('Ваша колесница'), findsOneWidget);
    // The own chariot shows its hidden values (player scope): stamina bars.
    expect(find.byType(LinearProgressIndicator), findsWidgets);
    expect(find.text('скрыто'), findsNothing);
    await host.close();
  });

  testWidgets('a step stops at the decision; the answer and more steps go on', (
    tester,
  ) async {
    final (host, session) = await open(tester);
    await settle(tester);
    await tester.tap(find.byKey(const Key('game-step')));
    await settle(tester);
    expect(session.status, GameStatus.deciding);
    expect(find.byKey(const Key('game-decision')), findsOneWidget);
    expect(find.textContaining('совет'), findsOneWidget);
    expect(find.textContaining('Нужно решение'), findsOneWidget);
    // The step button waits for the decision.
    expect(
      tester.widget<FilledButton>(find.byKey(const Key('game-step'))).onPressed,
      isNull,
    );

    await expectLater(
      find.byType(MaterialApp),
      matchesGoldenFile('goldens/game_light_decision.png'),
    );

    // The recommended action (the recorded answer).
    await tester.tap(find.textContaining('совет'));
    await settle(tester);
    expect(host.unexpected, isEmpty);
    expect(session.status, GameStatus.ready);
    expect(find.byKey(const Key('game-decision')), findsNothing);

    await tester.tap(find.byKey(const Key('game-step')));
    await settle(tester);
    await tester.tap(find.byKey(const Key('game-step')));
    await settle(tester);
    expect(host.unexpected, isEmpty);
    expect(session.tick, 20);
    expect(find.textContaining('Тик 20'), findsOneWidget);
    await host.close();
  });

  testWidgets('playback runs smoothly through the step\'s ticks', (
    tester,
  ) async {
    final (host, session) = await open(tester);
    await settle(tester);
    await tester.tap(find.byKey(const Key('game-step')));
    await settle(tester);
    await tester.tap(find.textContaining('совет'));
    await settle(tester);
    await tester.tap(find.byKey(const Key('game-step')));
    await tester.pump();
    await tester.pump();
    // Half a second into a one-second step: the screen is between ticks.
    await tester.pump(const Duration(milliseconds: 500));
    final status = tester
        .widget<Text>(find.byKey(const Key('game-status')))
        .data!;
    final shown = int.parse(RegExp(r'Тик (\d+)').firstMatch(status)!.group(1)!);
    expect(shown, inInclusiveRange(1, 9));
    await settle(tester);
    expect(
      tester.widget<Text>(find.byKey(const Key('game-status'))).data,
      contains('Тик 10'),
    );
    expect(session.status, GameStatus.ready);
    await host.close();
  });

  testWidgets('a withdraw signal asks first', (tester) async {
    final (host, _) = await open(tester);
    await settle(tester);
    await tester.tap(find.byKey(const Key('signal-withdraw')));
    await tester.pumpAndSettle();
    expect(find.text('Снять колесницу с заезда?'), findsOneWidget);
    await tester.tap(find.text('Отмена'));
    await tester.pumpAndSettle();
    expect(host.sent.where((c) => c['cmd'] == 'signal'), isEmpty);
    await host.close();
  });
}
