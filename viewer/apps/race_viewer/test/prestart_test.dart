// G5: the pre-start window — the choice model and the window against a
// host: choosing type, track, laps, crews and the player's crew, a refused
// start, a race started from the window, back to the choice mid-race.
import 'dart:async';
import 'dart:convert';
import 'dart:io';

import 'package:flutter/services.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:material_ui/material_ui.dart';
import 'package:race_presentation_protocol/race_session.dart';
import 'package:race_viewer/game/game_app.dart';
import 'package:race_viewer/game/quick_setup.dart';
import 'package:race_viewer/game/race_choice.dart';

import 'game_test.dart' show FakeHost;
import 'test_support.dart';

String _helloLine() {
  final entry = jsonDecode(
    File('test/data/game_transcript.jsonl').readAsLinesSync().first,
  ) as Map<String, Object?>;
  return (entry['reply']! as List<Object?>).first! as String;
}

RosterSummary _roster() => (parseSessionMessage(
  jsonDecode(_helloLine()) as Map<String, Object?>,
) as SessionHello).roster;

/// A host that says hello and answers start as told.
final class ScriptedHost {
  ScriptedHost() {
    _output.add(utf8.encode('${_helloLine()}\n'));
  }
  final _output = StreamController<List<int>>();
  final sent = <Map<String, Object?>>[];
  String? reply;
  Stream<List<int>> get output => _output.stream;
  void send(String line) {
    sent.add(jsonDecode(line) as Map<String, Object?>);
    final answer = reply;
    if (answer != null) {
      scheduleMicrotask(() => _output.add(utf8.encode('$answer\n')));
    }
  }

  Future<void> close() => _output.close();
}

void main() {
  group('RaceChoice', () {
    test('the initial choice is the quick setup', () {
      final roster = _roster();
      expect(
        jsonEncode(RaceChoice.initial(roster, seed: 5).toSetup()),
        jsonEncode(quickSetup(roster, seed: 5)),
      );
    });

    test('a race type sets the horses of every crew', () {
      final choice = RaceChoice.initial(_roster());
      choice.setRaceType('race.quadriga');
      expect(choice.crews.every((c) => c.horseIds.length == 4), isTrue);
      expect(choice.problems(), isEmpty);
      final horses = choice.crews.expand((c) => c.horseIds).toList();
      expect(
        horses.toSet(),
        hasLength(horses.length),
        reason: 'no horse twice',
      );
      choice.setRaceType('race.single');
      expect(choice.crews.every((c) => c.horseIds.length == 1), isTrue);
      expect(choice.problems(), isEmpty);
    });

    test('crews come and go; the player drives at most one', () {
      final choice = RaceChoice.initial(_roster());
      final before = choice.crews.length;
      choice.removeCrew(5);
      expect(choice.crews, hasLength(before - 1));
      expect(choice.addCrew(), isTrue);
      expect(choice.crews, hasLength(before));
      choice.togglePlayer(2);
      expect(
        [for (final c in choice.crews) c.player],
        [false, false, true, false, false, false],
      );
      choice.togglePlayer(2);
      expect(
        choice.crews.every((c) => !c.player),
        isTrue,
        reason: 'watching only',
      );
      while (choice.canAddCrew) {
        choice.addCrew();
      }
      expect(choice.crews.length, lessThanOrEqualTo(choice.maxCrews));
      expect(choice.problems(), isEmpty);
    });

    test('problems name what is wrong', () {
      final choice = RaceChoice.initial(_roster());
      choice.crews[1].driverId = choice.crews[0].driverId;
      choice.crews[2].horseIds = [...choice.crews[0].horseIds];
      choice.crews[3].chariotId = choice.crews[0].chariotId;
      final problems = choice.problems();
      expect(problems.where((p) => p.contains('уже правит')), hasLength(1));
      expect(problems.where((p) => p.contains('другой упряжке')), hasLength(2));
      expect(problems.where((p) => p.contains('уже занята')), hasLength(1));
      expect(choice.isRepeated(choice.crews[0].driverId), isTrue);
      choice.crews.clear();
      expect(choice.problems(), contains('Нет ни одного экипажа.'));
    });

    test('laps: the type, else the track; set ones go into the setup', () {
      final choice = RaceChoice.initial(_roster());
      expect(choice.effectiveLaps, choice.track!.laps);
      expect(choice.toSetup().containsKey('laps'), isFalse);
      choice.laps = 5;
      expect(choice.toSetup()['laps'], 5);
      choice.setRaceType('race.single');
      expect(choice.laps, isNull, reason: 'a new race type resets the laps');
    });
  });

  group('window', () {
    final glyphs = loadArenaFromDesign();
    setUpAll(loadInter);

    Future<void> pumpApp(
      WidgetTester tester,
      GameSession session, {
      int? seed,
    }) async {
      tester.view.physicalSize = const Size(1280, 720);
      tester.view.devicePixelRatio = 1;
      addTearDown(tester.view.reset);
      await tester.pumpWidget(
        GameApp(session: session, glyphs: glyphs, initialSeed: seed),
      );
      for (var i = 0; i < 10; i++) {
        await tester.pump(const Duration(milliseconds: 50));
      }
    }

    testWidgets('choosing a race and a refused start', (tester) async {
      final host = ScriptedHost()
        ..reply =
            '{"kind":"session.rejected","cmd":"start","reason":"invalid_setup","issues":["too_many_crews at crews: x"]}';
      final session = GameSession(output: host.output, send: host.send);
      await pumpApp(tester, session, seed: 9);
      expect(find.byKey(const Key('prestart')), findsOneWidget);
      expect(find.text('Гонка колесниц · выбор заезда'), findsOneWidget);
      await expectLater(
        find.byType(MaterialApp),
        matchesGoldenFile('goldens/game_light_prestart.png'),
      );

      await tester.tap(find.byKey(const Key('race-type-race.quadriga')));
      await tester.pump();
      await tester.tap(find.byKey(const Key('track-track.small_oval')));
      await tester.pump();
      await tester.tap(find.byKey(const Key('laps-plus')));
      await tester.pump();
      await tester.ensureVisible(find.byKey(const Key('crew-5-remove')));
      await tester.pump();
      await tester.tap(find.byKey(const Key('crew-5-remove')));
      await tester.pump();
      await tester.ensureVisible(find.byKey(const Key('crew-1-player')));
      await tester.tap(find.byKey(const Key('crew-1-player')));
      await tester.pump();
      expect(tester.takeException(), isNull);
      await tester.tap(find.byKey(const Key('prestart-start')));
      for (var i = 0; i < 10; i++) {
        await tester.pump(const Duration(milliseconds: 50));
      }
      final start = host.sent.single;
      expect(start['cmd'], 'start');
      final setup = start['setup']! as Map<String, Object?>;
      expect(setup['raceTypeId'], 'race.quadriga');
      expect(setup['trackId'], 'track.small_oval');
      expect(setup['laps'], 4);
      expect(setup['seed'], 9);
      final crews = (setup['crews']! as List<Object?>)
          .cast<Map<String, Object?>>();
      expect(crews, hasLength(5));
      expect(
        crews.every((c) => (c['horseIds']! as List<Object?>).length == 4),
        isTrue,
      );
      expect(
        [for (final c in crews) c['controlMode']],
        [null, 'player_driver', null, null, null],
      );
      // The host refused: back to the choice, with why, the choice kept.
      expect(find.byKey(const Key('prestart')), findsOneWidget);
      expect(find.textContaining('выбор заезда не подходит'), findsWidgets);
      await host.close();
    });

    testWidgets(
      'a race started from the window; back to the choice and to the race',
      (tester) async {
        final host = FakeHost();
        final session = GameSession(output: host.output, send: host.send);
        await pumpApp(tester, session, seed: 1);
        await tester.tap(find.byKey(const Key('prestart-start')));
        for (var i = 0; i < 40; i++) {
          await tester.pump(const Duration(milliseconds: 100));
        }
        expect(
          host.unexpected,
          isEmpty,
          reason: 'the default choice is the recorded quick race',
        );
        expect(session.status, GameStatus.ready);
        expect(find.byKey(const Key('game-map')), findsOneWidget);
        expect(
          find.textContaining('Гонка колесниц · Большой овал · Биги'),
          findsOneWidget,
        );

        // Keys do not reach the hidden race while choosing.
        await tester.tap(find.byKey(const Key('choose-race')));
        await tester.pumpAndSettle();
        expect(find.text('Выбрать другой заезд?'), findsOneWidget);
        await tester.tap(find.text('К выбору'));
        await tester.pumpAndSettle();
        expect(find.byKey(const Key('prestart')), findsOneWidget);
        await tester.sendKeyEvent(LogicalKeyboardKey.space);
        await tester.pump();
        expect(host.sent.where((c) => c['cmd'] == 'step'), isEmpty);
        await tester.tap(find.byKey(const Key('back-to-race')));
        for (var i = 0; i < 5; i++) {
          await tester.pump(const Duration(milliseconds: 100));
        }
        expect(find.byKey(const Key('game-map')), findsOneWidget);
        await tester.tap(find.byKey(const Key('game-step')));
        for (var i = 0; i < 40; i++) {
          await tester.pump(const Duration(milliseconds: 100));
        }
        expect(host.unexpected, isEmpty);
        expect(session.status, GameStatus.deciding);
        await host.close();
      },
    );
  });
}
