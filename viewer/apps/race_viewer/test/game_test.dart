// G4: the game window against a recorded race-session/1 transcript of the
// real host (test/data/game_transcript.jsonl, viewer/tool/
// record_game_transcript.py): four parts, steps, the player's decision,
// signals, the own chariot's hidden values, and a golden picture.
import 'dart:async';
import 'dart:convert';
import 'dart:io';

import 'package:flutter/services.dart';
import 'package:material_ui/material_ui.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:race_presentation_protocol/race_session.dart';
import 'package:race_viewer/game/game_app.dart';
import 'package:race_viewer/game/crew_card.dart';
import 'package:race_viewer/game/crew_panels.dart';
import 'package:race_viewer/game/quick_setup.dart';
import 'package:race_viewer/painter/prepared_frame_painter.dart';
import 'package:race_presentation_protocol/race_presentation_protocol.dart'
    show CrewPresentation, PresentationSnapshot, SectionKind;

import 'test_support.dart';

/// Answers each command with the recorded reply, checking that the window
/// sent the recorded command.
final class FakeHost {
  FakeHost([String file = 'test/data/game_transcript.jsonl']) {
    for (final line in File(file).readAsLinesSync()) {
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

  Future<(FakeHost, GameSession)> open(
    WidgetTester tester, {
    String file = 'test/data/game_transcript.jsonl',
    Size size = const Size(1440, 900),
    double speed = 1,
  }) async {
    tester.view.physicalSize = size;
    tester.view.devicePixelRatio = 1;
    addTearDown(tester.view.reset);
    final host = FakeHost(file);
    final session = GameSession(output: host.output, send: host.send);
    await tester.pumpWidget(
      GameApp(
        session: session,
        glyphs: glyphs,
        chooseSetup: (roster, race) => quickSetup(roster, seed: 1),
        initialSpeed: speed,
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
    expect(session.error, isNull);
    expect(host.unexpected, isEmpty);
    expect(host.sent.first['cmd'], 'start');
    expect(session.status, GameStatus.ready);
    expect(find.byKey(const Key('participants')), findsOneWidget);
    expect(find.byKey(const Key('game-map')), findsOneWidget);
    // H5: the map's legend names the race's section types, no more.
    final kinds = {
      for (final s in session.race!.begin!.track.sections) s.kind.name,
    };
    for (final kind in SectionKind.values) {
      expect(
        find.byKey(Key('legend-${kind.name}')),
        kinds.contains(kind.name) ? findsOneWidget : findsNothing,
        reason: kind.name,
      );
    }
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

  testWidgets(
    'a whole race: to the decision, Enter answers, the end, a new race',
    (tester) async {
      final (host, session) = await open(
        tester,
        file: 'test/data/game_full_transcript.jsonl',
        speed: 8,
      );
      await settle(tester);
      var decisions = 0;
      for (
        var round = 0;
        round < 60 && session.status != GameStatus.finished;
        round++
      ) {
        await tester.tap(find.byKey(const Key('game-to-decision')));
        // Playback runs through each 50-tick step before the next is asked.
        for (var i = 0; i < 400; i++) {
          await tester.pump(const Duration(milliseconds: 100));
          if (session.status == GameStatus.finished) break;
          if (session.status == GameStatus.deciding &&
              find.byKey(const Key('game-decision')).evaluate().isNotEmpty) {
            break;
          }
        }
        if (session.status != GameStatus.deciding) continue;
        // The decision shows only once the picture has reached its tick.
        final status = tester
            .widget<Text>(find.byKey(const Key('game-status')))
            .data!;
        expect(status, contains('Тик ${session.tick}'));
        await tester.sendKeyEvent(LogicalKeyboardKey.enter);
        decisions++;
        await settle(tester);
        expect(host.unexpected, isEmpty, reason: 'decision $decisions');
      }
      expect(session.status, GameStatus.finished);
      expect(decisions, greaterThan(5));
      await settle(tester);
      final log = find.descendant(
        of: find.byKey(const Key('game-log')),
        matching: find.byType(Text),
      );
      final texts = [
        for (final e in log.evaluate()) (e.widget as Text).data ?? '',
      ];
      final outcome = texts.where((t) => t.contains('Итог')).toList();
      expect(outcome, hasLength(1));
      expect(outcome.single, contains('заезд завершён'));
      expect(outcome.single, contains('первым пришёл'));
      expect(outcome.single, contains('ваше место'));
      // Finished crews show it instead of a gap.
      expect(find.textContaining('финишировал'), findsWidgets);

      await tester.tap(find.byKey(const Key('game-new-race')));
      await settle(tester);
      expect(host.unexpected, isEmpty);
      expect(session.status, GameStatus.ready);
      final fresh = [
        for (final e
            in find
                .descendant(
                  of: find.byKey(const Key('game-log')),
                  matching: find.byType(Text),
                )
                .evaluate())
          (e.widget as Text).data ?? '',
      ];
      expect(
        fresh.where((t) => t.contains('Итог') || t.contains('Нужно решение')),
        isEmpty,
        reason: 'a new race starts a new log',
      );
      await host.close();
    },
  );

  testWidgets(
    'keys: Enter steps when no decision waits; digits only answer a decision',
    (tester) async {
      final (host, session) = await open(tester);
      await settle(tester);
      await tester.sendKeyEvent(LogicalKeyboardKey.digit1);
      await tester.pump();
      expect(host.sent.where((c) => c['cmd'] == 'action'), isEmpty);
      await tester.sendKeyEvent(LogicalKeyboardKey.enter);
      await settle(tester);
      expect(host.sent.last['cmd'], 'step');
      expect(session.status, GameStatus.deciding);
      await tester.sendKeyEvent(LogicalKeyboardKey.enter);
      await settle(tester);
      expect(host.sent.last['cmd'], 'action');
      expect(host.unexpected, isEmpty);
      await host.close();
    },
  );

  testWidgets('the default window size fits the decision without overflow', (
    tester,
  ) async {
    final (host, session) = await open(tester, size: const Size(1280, 720));
    await settle(tester);
    await tester.tap(find.byKey(const Key('game-step')));
    await settle(tester);
    expect(session.status, GameStatus.deciding);
    final first = tester.getRect(find.byKey(const Key('action-accelerate')));
    expect(
      first.bottom,
      lessThanOrEqualTo(720),
      reason: 'the first options are in view',
    );
    expect(tester.takeException(), isNull);
    await host.close();
  });

  testWidgets('the smallest window (960x600) has no overflow', (tester) async {
    final (host, _) = await open(tester, size: const Size(960, 600));
    await settle(tester);
    await tester.tap(find.byKey(const Key('game-step')));
    await settle(tester);
    expect(tester.takeException(), isNull);
    // H5: the legend stays inside the map, clear of the fit button, and
    // fits in the dark theme too.
    final map = tester.getRect(find.byKey(const Key('game-map')));
    final legend = tester.getRect(find.byKey(const Key('section-legend')));
    final fit = tester.getRect(find.byIcon(Icons.fit_screen));
    expect(
      map.contains(legend.topLeft) && map.contains(legend.bottomRight),
      isTrue,
      reason: '$legend in $map',
    );
    expect(legend.overlaps(fit), isFalse);
    await tester.tap(find.byIcon(Icons.dark_mode));
    await settle(tester);
    expect(tester.takeException(), isNull);
    expect(find.byKey(const Key('section-legend')), findsOneWidget);
    await host.close();
  });

  testWidgets('the map pans under its legend (H5)', (tester) async {
    final (host, _) = await open(tester);
    await settle(tester);
    final legend = find.byKey(const Key('section-legend'));
    final before = tester.widget<CustomPaint>(
      find.byKey(const Key('game-map')),
    );
    await tester.dragFrom(tester.getCenter(legend), const Offset(40, -30));
    await settle(tester);
    final after = tester.widget<CustomPaint>(find.byKey(const Key('game-map')));
    expect(
      (after.painter! as PreparedFramePainter).camera,
      isNot(same((before.painter! as PreparedFramePainter).camera)),
      reason: 'a drag over the legend moves the map',
    );
    await host.close();
  });

  testWidgets('a crew card opens from the participants list (H6)', (
    tester,
  ) async {
    final (host, session) = await open(tester);
    await settle(tester);
    final started = session.started!;
    final crews = session.race!.begin!.crews;
    final own = crews.firstWhere((c) => started.playerCrews.contains(c.crewId));
    final rival = crews.firstWhere(
      (c) => !started.playerCrews.contains(c.crewId),
    );
    expect(find.byKey(const Key('crew-card')), findsNothing);

    // A rival: the race, the chariot's parts, names; nothing hidden.
    await tester.tap(find.byKey(Key('participant-${rival.crewId}')));
    await tester.pump();
    final card = find.byKey(const Key('crew-card'));
    expect(card, findsOneWidget);
    expect(
      find.descendant(of: card, matching: find.text('В заезде')),
      findsOneWidget,
    );
    expect(
      find.descendant(of: card, matching: find.textContaining('каркас')),
      findsWidgets,
    );
    expect(find.byKey(const Key('crew-card-hidden')), findsOneWidget);
    expect(
      find.descendant(of: card, matching: find.text('Мировоззрение')),
      findsNothing,
    );
    expect(
      find.descendant(of: card, matching: find.text('Силы')),
      findsNothing,
    );
    expect(
      find.byKey(Key('crew-card-character-${rival.driverId}')),
      findsOneWidget,
    );
    for (final h in rival.horseIds) {
      expect(find.byKey(Key('crew-card-character-$h')), findsOneWidget);
    }

    // The player's own crew: forces, characters and relationships too.
    await tester.tap(find.byKey(Key('participant-${own.crewId}')));
    await tester.pump();
    expect(find.byKey(const Key('crew-card-hidden')), findsNothing);
    expect(
      find.descendant(of: card, matching: find.text('Мировоззрение')),
      findsNWidgets(1 + own.horseIds.length),
    );
    expect(
      find.descendant(of: card, matching: find.text('Силы')),
      findsNWidgets(1 + own.horseIds.length),
    );
    // The relationships inside the crew that are not 0 0 0.
    final roster = session.roster!;
    final members = [own.driverId, ...own.horseIds];
    final pairs = [
      for (final a in members)
        for (final b in members)
          if (a != b && !roster.relationOf(a, b).isNone) (a, b),
    ];
    expect(pairs, isNotEmpty, reason: 'the default relations give some');
    expect(
      find.descendant(of: card, matching: find.text('Отношения в экипаже')),
      findsOneWidget,
    );
    for (final (a, b) in pairs) {
      expect(
        find.descendant(
          of: card,
          matching: find.text('${roster.nameOf(a)} → ${roster.nameOf(b)}'),
        ),
        findsOneWidget,
      );
    }
    expect(tester.takeException(), isNull);

    // Closed by its button, by Esc, and by pressing the same crew again.
    await tester.tap(find.byKey(const Key('crew-card-close')));
    await tester.pump();
    expect(card, findsNothing);
    await tester.tap(find.byKey(Key('participant-${rival.crewId}')));
    await tester.pump();
    expect(card, findsOneWidget);
    await tester.tap(find.byKey(Key('participant-${rival.crewId}')));
    await tester.pump();
    expect(card, findsNothing);
    await tester.tap(find.byKey(Key('participant-${rival.crewId}')));
    await tester.pump();
    // Esc closes it even while a control holds the focus.
    await tester.sendKeyEvent(LogicalKeyboardKey.tab);
    await tester.pump();
    await tester.sendKeyEvent(LogicalKeyboardKey.escape);
    await tester.pump();
    expect(card, findsNothing, reason: 'Esc closes the card');
    await host.close();
  });

  testWidgets('the crew card fits the smallest window (H6)', (tester) async {
    final (host, session) = await open(tester, size: const Size(960, 600));
    await settle(tester);
    final own = session.started!.playerCrews.first;
    await tester.tap(find.byKey(Key('participant-$own')));
    await tester.pump();
    expect(tester.takeException(), isNull);
    final map = tester.getRect(find.byKey(const Key('game-map')));
    final card = tester.getRect(find.byKey(const Key('crew-card')));
    expect(
      map.contains(card.topLeft) &&
          map.contains(card.bottomRight - const Offset(1, 1)),
      isTrue,
      reason: '$card in $map',
    );
    await expectLater(
      find.byType(MaterialApp),
      matchesGoldenFile('goldens/game_light_crew_card.png'),
    );
    await host.close();
  });

  testWidgets('a rival card hides forces and condition even when the race '
      'view carries them (debug scope); a ready chariot shows its condition '
      '(H6)', (tester) async {
    final (host, session) = await open(tester);
    await settle(tester);
    final race = session.race!;
    final begin = race.begin!;
    final own = session.started!.playerCrews.first;
    final rival = begin.crews.firstWhere((c) => c.crewId != own).crewId;
    final shown = race.snapshots.last;
    const debug = {
      'driver.stamina': 0.5,
      'horse1.stamina': 0.4,
      'frameCondition': 0.9,
      'runningGearCondition': 0.8,
      'harnessCondition': 0.7,
      'driver.fear': 40,
      'driver.willToWin': 60,
    };
    final snapshot = PresentationSnapshot(
      revision: shown.revision,
      tick: shown.tick,
      status: shown.status,
      crews: [
        for (final c in shown.crews)
          CrewPresentation(
            crewId: c.crewId,
            lap: c.lap,
            sectionId: c.sectionId,
            progressMeters: c.progressMeters,
            lateralMeters: c.lateralMeters,
            speedMps: c.speedMps,
            state: c.state,
            badges: c.badges,
            lane: c.lane,
            debug: debug,
          ),
      ],
    );
    Future<void> show(String crewId, RaceNames names) async {
      await tester.pumpWidget(
        MaterialApp(
          home: Scaffold(
            body: CrewCard(
              snapshot: snapshot,
              names: names,
              crewId: crewId,
              onClose: () {},
            ),
          ),
        ),
      );
    }

    final roster = session.roster!;
    await show(rival, RaceNames(begin, roster, [own]));
    expect(find.text('Силы'), findsNothing);
    expect(find.text('Страх'), findsNothing);
    expect(find.textContaining(RegExp(r'состояние \d')), findsNothing);
    expect(find.byKey(const Key('crew-card-hidden')), findsOneWidget);
    // The player's own ready chariot (no parts given): its condition shows.
    await show(
      own,
      RaceNames(begin, roster, [own], chariots: {own: 'Старая колесница'}),
    );
    expect(find.text('Старая колесница'), findsOneWidget);
    expect(find.text('Каркас'), findsOneWidget);
    expect(find.text('состояние 90%'), findsOneWidget);
    expect(find.text('Страх'), findsOneWidget);
    expect(find.byKey(const Key('crew-card-hidden')), findsNothing);
    await host.close();
  });
}
