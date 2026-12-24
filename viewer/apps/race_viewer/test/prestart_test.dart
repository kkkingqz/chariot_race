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
import 'package:race_viewer/game/prestart_panel.dart';
import 'package:race_viewer/game/quick_setup.dart';
import 'package:race_viewer/game/race_choice.dart';
import 'package:race_viewer/game/section_legend.dart';
import 'package:race_presentation_protocol/race_presentation_protocol.dart'
    show SectionKind;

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
    test('the initial choice is the recorded quick race', () {
      final entry = jsonDecode(
        File('test/data/game_transcript.jsonl').readAsLinesSync()[1],
      ) as Map<String, Object?>;
      final recorded = (entry['cmd']! as Map<String, Object?>)['setup'];
      expect(
        jsonEncode(
          RaceChoice.initial(_roster(), seed: 1, randomTrack: false).toSetup(),
        ),
        jsonEncode(recorded),
      );
      expect(jsonEncode(quickSetup(_roster(), seed: 1)), jsonEncode(recorded));
    });

    test('picking an entry used elsewhere swaps the two places', () {
      final choice = RaceChoice.initial(_roster());
      final a = choice.crews[0], b = choice.crews[3];
      final (driverA, driverB) = (a.driverId, b.driverId);
      choice.assign(0, RaceChoice.driverSlot, driverB);
      expect((a.driverId, b.driverId), (driverB, driverA));
      final horseB = b.horseIds[1], horseA = a.horseIds[0];
      choice.assign(0, 0, horseB);
      expect(a.horseIds[0], horseB);
      expect(b.horseIds[1], horseA);
      expect(choice.problems(), isEmpty);
      expect(choice.usedBy(a.driverId, RaceChoice.driverSlot, 3), 0);
      expect(choice.usedBy(a.driverId, RaceChoice.driverSlot, 0), isNull);
      // A full race of quadrigas can still be rearranged.
      choice.setRaceType('race.quadriga');
      final horse = choice.crews[5].horseIds[3];
      choice.assign(0, 0, horse);
      expect(choice.crews[0].horseIds[0], horse);
      expect(choice.problems(), isEmpty);
    });

    test('chariots of parts: different ones at first, any part per crew', () {
      final roster = _roster();
      final choice = RaceChoice.initial(roster);
      expect(roster.chariots, isEmpty, reason: 'no ready chariots (H2)');
      expect(roster.componentsOf(RaceChoice.kindFrame), hasLength(3));
      final chariots = {
        for (final c in choice.crews) (c.frameId, c.gearId, c.harnessId),
      };
      expect(chariots.length, greaterThan(1));
      choice.setPart(1, RaceChoice.kindHarness, 'harness.loose');
      final setup = choice.toSetup();
      final crew =
          ((setup['crews']! as List<Object?>)[1]! as Map<String, Object?>);
      expect(crew['harnessTypeId'], 'harness.loose');
      expect(crew.containsKey('chariotId'), isFalse);
      expect(
        choice.chariotName(choice.crews[1]),
        startsWith('${roster.nameOf(choice.crews[1].frameId)}, '),
      );
      expect(choice.chariotName(choice.crews[1]), endsWith('свободная сбруя'));
      // A new crew gets parts too, even when every crew is out.
      while (choice.canAddCrew) {
        choice.addCrew();
      }
      expect(choice.crews, hasLength(RaceChoice.crewLimit));
      expect(choice.problems(), isEmpty);
    });

    test('a part reads by what it does and by its short name', () {
      const frame = RosterComponent('f', 'frame', 'Лёгкий каркас', {
        'massKg': 130,
        'handling': 1.05,
        'durability': 0.8,
      });
      expect(partDetails(frame), '130 кг · управляемость 1.05 · прочность 0.8');
      expect(partShortName(frame), 'Лёгкий');
      const gear = RosterComponent('g', 'running_gear', 'Ходовая', {
        'rollingDrag': 0.025,
      });
      expect(partDetails(gear), 'сопротивление 0.025');
      expect(partShortName(gear), 'Ходовая', reason: 'nothing left: the name');
    });

    test('a new crew gets a chariot no crew has yet', () {
      final choice = RaceChoice.initial(_roster())..removeCrew(2);
      choice.addCrew();
      final chariots = {
        for (final c in choice.crews) (c.frameId, c.gearId, c.harnessId),
      };
      expect(chariots, hasLength(choice.crews.length));
    });

    test('characters\' values for this race go into the setup (H3)', () {
      final roster = _roster();
      final choice = RaceChoice.initial(roster);
      final id = choice.crews[0].driverId;
      final base = roster.values[id]!;
      expect(base.worldview.others, 'kind');
      expect(roster.skillList, isNotEmpty);
      choice.edit(id, (v) {
        v.attributes['charisma'] = 6;
        v.worldview = v.worldview.copyWith(rules: 'chaotic');
        v.skills['reins'] = 5;
        v.traits.add('trait.proud');
      });
      expect(choice.edits.keys, [id]);
      expect(
        roster.values[id]!.attributes['charisma'],
        base.attributes['charisma'],
      );
      final setup = choice.toSetup();
      final values =
          (setup['characters']! as List<Object?>).single!
              as Map<String, Object?>;
      expect(values['characterId'], id);
      expect((values['attributes']! as Map)['charisma'], 6);
      expect((values['worldview']! as Map)['rules'], 'chaotic');
      expect((values['skills']! as Map)['reins'], 5);
      // A copy keeps the edits apart.
      final copy = choice.copy();
      copy.edit(id, (v) => v.attributes['charisma'] = 1);
      expect(choice.valuesOf(id)!.attributes['charisma'], 6);
      // Back to the roster's values: the edit is dropped.
      choice.edit(id, (v) {
        v.attributes['charisma'] = base.attributes['charisma']!;
        v.worldview = base.worldview;
        v.skills
          ..clear()
          ..addAll(base.skills);
        v.traits
          ..clear()
          ..addAll(base.traits);
      });
      expect(choice.edits, isEmpty);
      expect(choice.toSetup().containsKey('characters'), isFalse);
      // A skill the character lacks, raised and set back to 3, leaves no
      // edit; a trait added and removed neither.
      final missing = roster.skillList
          .firstWhere(
            (s) => s.roles.contains('driver') && !base.skills.containsKey(s.id),
          )
          .id;
      choice.edit(id, (v) => v.skills[missing] = 4);
      expect(choice.edits.keys, [id]);
      choice.edit(id, (v) => v.skills[missing] = 3);
      expect(choice.edits, isEmpty);
      choice.edit(id, (v) => v.traits.add('trait.reckless'));
      choice.edit(id, (v) => v.traits.remove('trait.reckless'));
      expect(choice.edits, isEmpty);
      // A character not in the race is kept but not sent.
      final outsider = roster.drivers.last.id;
      expect(choice.racing.contains(outsider), isFalse);
      choice.edit(outsider, (v) => v.attributes['will'] = 1);
      expect(choice.toSetup().containsKey('characters'), isFalse);
      expect(choice.racingEdits, 0, reason: 'the button counts racing ones');
    });

    test('relationships for this race go into the setup (H4)', () {
      final roster = _roster();
      final choice = RaceChoice.initial(roster);
      final a = choice.crews[0].driverId;
      final b = choice.crews[1].driverId;
      final horse = choice.crews[0].horseIds.first;
      expect(roster.relations, isNotEmpty);
      final base = choice.relationOf(a, b);
      choice.setRelation(a, b, base.withValue('trust', 3));
      choice.setRelation(horse, a, const Relation(affection: -2));
      expect(choice.relationOf(a, b).trust, 3);
      expect(choice.racingEdits, 2);
      var sent = choice.toSetup()['relationships']! as List<Object?>;
      expect(sent, hasLength(2));
      expect(
        sent,
        contains(
          equals({
            'fromId': horse,
            'toId': a,
            'affection': -2,
            'trust': 0,
            'respect': 0,
          }),
        ),
      );
      // A copy keeps them apart; back to the roster's drops the change.
      final copy = choice.copy();
      copy.setRelation(a, b, Relation.none);
      expect(choice.relationOf(a, b).trust, 3);
      choice.setRelation(a, b, base);
      expect(choice.relationEdits.keys, [(horse, a)]);
      // 0 0 0 over a roster pair is sent: it removes the pair in this race.
      final pair = roster.relations.keys.firstWhere(
        (p) => choice.racing.contains(p.$1) && choice.racing.contains(p.$2),
      );
      choice.setRelation(pair.$1, pair.$2, Relation.none);
      sent = choice.toSetup()['relationships']! as List<Object?>;
      expect(sent, contains(equals(Relation.none.toJson(pair.$1, pair.$2))));
      // Not to itself; pairs with someone not racing are kept but not sent.
      choice.setRelation(a, a, const Relation(trust: 1));
      expect(choice.relationEdits.containsKey((a, a)), isFalse);
      final outsider = roster.drivers.last.id;
      choice.setRelation(a, outsider, const Relation(trust: 1));
      sent = choice.toSetup()['relationships']! as List<Object?>;
      expect(sent.every((r) => (r! as Map)['toId'] != outsider), isTrue);
      expect(choice.racingEdits, 2);
    });

    test('crews move up and down the start order', () {
      final choice = RaceChoice.initial(_roster());
      final first = choice.crews[0];
      choice.move(0, 1);
      expect(choice.crews[1], same(first));
      choice.move(1, -1);
      expect(choice.crews[0], same(first));
      choice.move(0, -1);
      expect(choice.crews[0], same(first), reason: 'no move past the top');
    });

    test('crew IDs stay unique when two drivers would give the same', () {
      final roster = RosterSummary(
        rosterId: 'r',
        drivers: const [RosterEntry('driver.a', 'A'), RosterEntry('a', 'A2')],
        horses: const [RosterEntry('h1', 'H1'), RosterEntry('h2', 'H2')],
        chariots: const [],
        components: const [
          RosterComponent('f', 'frame', 'F', {}),
          RosterComponent('g', 'running_gear', 'G', {}),
          RosterComponent('h', 'harness', 'H', {}),
        ],
        tracks: const [RosterTrack('t', 'T', 1, 2)],
        raceTypes: const [RosterRaceType('race.single', 'S', 1)],
        raw: const {},
      );
      final choice = RaceChoice.initial(roster);
      expect(choice.crewIds(), ['crew.a', 'crew.a.2']);
    });

    test('the same race type again keeps the laps; the player crew stays', () {
      final choice = RaceChoice.initial(_roster());
      choice.laps = 7;
      choice.setRaceType(choice.raceTypeId!);
      expect(choice.laps, 7);
      choice.setRaceType('race.single');
      while (choice.canAddCrew) {
        choice.addCrew();
      }
      choice.togglePlayer(choice.crews.length - 1);
      final player = choice.crews.last;
      choice.setRaceType('race.quadriga');
      expect(choice.crews.length, lessThanOrEqualTo(choice.maxCrews));
      expect(choice.crews, contains(same(player)));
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
      // Two crews may race the same parts (H2); a missing part is a problem.
      choice.crews[3]
        ..frameId = choice.crews[0].frameId
        ..gearId = choice.crews[0].gearId
        ..harnessId = choice.crews[0].harnessId;
      choice.crews[4].gearId = 'gear.none';
      final problems = choice.problems();
      expect(problems.where((p) => p.contains('уже правит')), hasLength(1));
      expect(problems.where((p) => p.contains('другой упряжке')), hasLength(2));
      expect(
        problems.where((p) => p.contains('не выбрана ходовая')),
        hasLength(1),
      );
      expect(problems, hasLength(4));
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
      await tester.ensureVisible(find.byKey(const Key('laps-plus')));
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
        // The recorded race runs on the roster's first track.
        await tester.tap(find.byKey(const Key('track-track.big_oval')));
        await tester.pump();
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

    testWidgets('a host gone while choosing: Start is off and says why', (
      tester,
    ) async {
      final host = ScriptedHost();
      final session = GameSession(output: host.output, send: host.send);
      await pumpApp(tester, session, seed: 1);
      await host.close();
      for (var i = 0; i < 5; i++) {
        await tester.pump(const Duration(milliseconds: 50));
      }
      expect(session.status, GameStatus.closed);
      expect(find.byKey(const Key('prestart')), findsOneWidget);
      expect(
        tester
            .widget<FilledButton>(find.byKey(const Key('prestart-start')))
            .onPressed,
        isNull,
      );
      expect(find.textContaining('Симуляция закрыта'), findsOneWidget);
      expect(tester.takeException(), isNull);
    });

    testWidgets('a refused start mid-race keeps the old race\'s title', (
      tester,
    ) async {
      final host = ScriptedHost();
      final session = GameSession(output: host.output, send: host.send);
      await pumpApp(tester, session, seed: 1);
      // Replay the recorded start, then refuse the next one.
      final lines = File('test/data/game_transcript.jsonl').readAsLinesSync();
      final start =
          ((jsonDecode(lines[1]) as Map<String, Object?>)['reply']!
                  as List<Object?>)
              .cast<String>();
      host.reply = start.join('\n');
      await tester.tap(find.byKey(const Key('track-track.big_oval')));
      await tester.pump();
      await tester.tap(find.byKey(const Key('prestart-start')));
      for (var i = 0; i < 20; i++) {
        await tester.pump(const Duration(milliseconds: 100));
      }
      expect(
        find.textContaining('Гонка колесниц · Большой овал · Биги'),
        findsOneWidget,
      );
      await tester.tap(find.byKey(const Key('choose-race')));
      await tester.pumpAndSettle();
      await tester.tap(find.text('К выбору'));
      await tester.pumpAndSettle();
      await tester.tap(find.byKey(const Key('race-type-race.quadriga')));
      await tester.tap(find.byKey(const Key('track-track.small_oval')));
      await tester.pump();
      host.reply = '{"kind":"session.rejected","cmd":"start","reason":"invalid_setup","issues":["x"]}';
      await tester.tap(find.byKey(const Key('prestart-start')));
      for (var i = 0; i < 10; i++) {
        await tester.pump(const Duration(milliseconds: 50));
      }
      expect(find.byKey(const Key('prestart')), findsOneWidget);
      // Editing hides the old refusal; the edits survive going back and forth.
      expect(find.textContaining('выбор заезда не подходит'), findsWidgets);
      await tester.ensureVisible(find.byKey(const Key('laps-plus')));
      await tester.tap(find.byKey(const Key('laps-plus')));
      await tester.pump();
      expect(find.textContaining('выбор заезда не подходит'), findsNothing);
      await tester.tap(find.byKey(const Key('back-to-race')));
      for (var i = 0; i < 5; i++) {
        await tester.pump(const Duration(milliseconds: 100));
      }
      expect(
        find.textContaining('Гонка колесниц · Большой овал · Биги'),
        findsOneWidget,
      );
      await tester.tap(find.byKey(const Key('choose-race')));
      await tester.pumpAndSettle();
      await tester.tap(find.text('К выбору'));
      await tester.pumpAndSettle();
      expect(
        tester.widget<Text>(find.byKey(const Key('laps'))).data,
        '4',
        reason: 'small oval 3 + 1',
      );
      await host.close();
    });

    testWidgets('the track tab: a random track, edits, the setup carries it', (
      tester,
    ) async {
      final host = ScriptedHost()
        ..reply =
            '{"kind":"session.rejected","cmd":"start","reason":"invalid_setup","issues":["x"]}';
      final session = GameSession(output: host.output, send: host.send);
      await pumpApp(tester, session, seed: 4);
      await tester.tap(find.byKey(const Key('track-edit')));
      await tester.pump();
      expect(find.byKey(const Key('track-preview')), findsOneWidget);
      await expectLater(
        find.byType(MaterialApp),
        matchesGoldenFile('goldens/game_light_prestart_track.png'),
      );
      final first = find.byKey(const Key('section-0'));
      expect(first, findsOneWidget);
      // H5: a legend under the picture names the track's section types,
      // each once, in the map's colours; each section row shows its colour.
      final legend = find.byKey(const Key('section-legend'));
      expect(legend, findsOneWidget);
      expect(find.byKey(const Key('legend-straight')), findsOneWidget);
      expect(find.byKey(const Key('legend-turn')), findsOneWidget);
      // Only the types this track has.
      final legendKinds = tester
          .widgetList<SectionLegend>(find.byType(SectionLegend))
          .single
          .kinds
          .toSet();
      for (final kind in SectionKind.values) {
        expect(
          find.byKey(Key('legend-${kind.name}')),
          legendKinds.contains(kind) ? findsOneWidget : findsNothing,
          reason: kind.name,
        );
      }
      final swatch = tester.widget<SectionSwatch>(
        find.byKey(const Key('section-0-swatch')),
      );
      expect(swatch.kind, SectionKind.straight);
      // The first section stays a straight: no kind list, no remove.
      expect(
        find.descendant(
          of: first,
          matching: find.byKey(const Key('section-0-kind')),
        ),
        findsNothing,
      );
      expect(
        tester
            .widget<IconButton>(find.byKey(const Key('section-0-remove')))
            .onPressed,
        isNull,
      );
      await tester.tap(find.byKey(const Key('section-0-insert')));
      await tester.pumpAndSettle();
      await tester.tap(find.text('Препятствие').last);
      await tester.pumpAndSettle();
      expect(find.byKey(const Key('section-1-lane-0')), findsOneWidget);
      await tester.tap(find.byKey(const Key('section-1-lane-2')));
      await tester.pump();
      await tester.tap(find.byKey(const Key('section-1-length-plus')));
      await tester.pump();
      await tester.tap(find.byKey(const Key('lanes-plus')));
      await tester.pump();
      expect(find.text('Случайная трасса (изменена)'), findsNothing);
      expect(
        tester.widget<Text>(find.byKey(const Key('lanes'))).data,
        '5 дорожек',
      );
      expect(tester.takeException(), isNull);
      await tester.tap(find.byKey(const Key('prestart-start')));
      for (var i = 0; i < 10; i++) {
        await tester.pump(const Duration(milliseconds: 50));
      }
      final setup = host.sent.single['setup']! as Map<String, Object?>;
      expect(setup.containsKey('trackId'), isFalse);
      final track = setup['track']! as Map<String, Object?>;
      expect(track['trackId'], 'track.random');
      expect(track['laneCount'], 5);
      final sections = (track['sections']! as List<Object?>)
          .cast<Map<String, Object?>>();
      expect(sections.first['kind'], 'straight');
      expect(sections.last['kind'], 'straight');
      expect(sections[1]['kind'], 'obstacle');
      expect(sections[1]['lengthMeters'], 50.0);
      expect(
        (sections[1]['obstacles']! as List<Object?>).single,
        containsPair('lanes', [0, 2]),
      );
      // Picking a roster track after the edits goes back to it by ID.
      await tester.tap(find.byKey(const Key('track-track.small_oval')));
      await tester.pump();
      expect(find.byKey(const Key('track-own')), findsNothing);
      await host.close();
    });

    testWidgets('the smallest window (960x600): both tabs without overflow', (
      tester,
    ) async {
      final host = ScriptedHost();
      final session = GameSession(output: host.output, send: host.send);
      await pumpApp(tester, session, seed: 4);
      tester.view.physicalSize = const Size(960, 600);
      await tester.pump();
      expect(tester.takeException(), isNull);
      for (var seed = 0; seed < 8; seed++) {
        await tester.ensureVisible(find.byKey(const Key('track-random')));
        await tester.tap(find.byKey(const Key('track-random')));
        await tester.pump();
        await tester.tap(find.byKey(const Key('track-edit')));
        await tester.pump();
        expect(tester.takeException(), isNull, reason: 'track $seed');
        expect(find.byKey(const Key('section-0')), findsOneWidget);
        expect(find.byKey(const Key('section-1')), findsOneWidget);
      }
      await host.close();
    });

    testWidgets('parts picked in the window go into the setup', (tester) async {
      final host = ScriptedHost()
        ..reply =
            '{"kind":"session.rejected","cmd":"start","reason":"invalid_setup","issues":["x"]}';
      final session = GameSession(output: host.output, send: host.send);
      await pumpApp(tester, session, seed: 2);
      await tester.tap(find.byKey(const Key('crew-1-harness')));
      await tester.pumpAndSettle();
      expect(find.textContaining('контроль 1.15'), findsOneWidget);
      await tester.tap(find.text('Тугая сбруя').last);
      await tester.pumpAndSettle();
      await tester.tap(find.byKey(const Key('crew-1-frame')));
      await tester.pumpAndSettle();
      await tester.tap(find.text('Тяжёлый каркас').last);
      await tester.pumpAndSettle();
      expect(tester.takeException(), isNull);
      await tester.tap(find.byKey(const Key('prestart-start')));
      for (var i = 0; i < 10; i++) {
        await tester.pump(const Duration(milliseconds: 50));
      }
      final setup = host.sent.single['setup']! as Map<String, Object?>;
      final crew =
          (setup['crews']! as List<Object?>)[1]! as Map<String, Object?>;
      expect(crew['harnessTypeId'], 'harness.tight');
      expect(crew['frameTypeId'], 'frame.heavy');
      expect(crew.containsKey('chariotId'), isFalse);
      await host.close();
    });

    testWidgets('the characters tab edits values for this race', (
      tester,
    ) async {
      final host = ScriptedHost()
        ..reply =
            '{"kind":"session.rejected","cmd":"start","reason":"invalid_setup","issues":["x"]}';
      final session = GameSession(output: host.output, send: host.send);
      await pumpApp(tester, session, seed: 3);
      await tester.ensureVisible(find.byKey(const Key('characters-edit')));
      await tester.tap(find.byKey(const Key('characters-edit')));
      await tester.pump();
      expect(find.byKey(const Key('characters')), findsOneWidget);
      await expectLater(
        find.byType(MaterialApp),
        matchesGoldenFile('goldens/game_light_prestart_characters.png'),
      );
      // The first racing driver is shown; change worldview, a mental value,
      // a skill and a trait.
      await tester.tap(find.text('Злой'));
      await tester.pump();
      await tester.tap(find.byKey(const Key('attr-charisma-plus')));
      await tester.pump();
      await tester.ensureVisible(find.byKey(const Key('skill-reins-plus')));
      await tester.tap(find.byKey(const Key('skill-reins-plus')));
      await tester.pump();
      await tester.ensureVisible(find.byKey(const Key('trait-trait.reckless')));
      await tester.tap(find.byKey(const Key('trait-trait.reckless')));
      await tester.pump();
      expect(find.text('Персонажи: изменено 1'), findsOneWidget);
      // A horse has horse skills.
      await tester.tap(find.byKey(const Key('character-horse.ventus')));
      await tester.pump();
      expect(find.byKey(const Key('skill-obedience')), findsOneWidget);
      expect(find.byKey(const Key('skill-reins')), findsNothing);
      expect(tester.takeException(), isNull);
      await tester.tap(find.byKey(const Key('prestart-start')));
      for (var i = 0; i < 10; i++) {
        await tester.pump(const Duration(milliseconds: 50));
      }
      final setup = host.sent.single['setup']! as Map<String, Object?>;
      final values =
          (setup['characters']! as List<Object?>).single!
              as Map<String, Object?>;
      expect(values['characterId'], 'driver.cassius');
      expect((values['worldview']! as Map)['others'], 'evil');
      expect((values['traits']! as List), contains('trait.reckless'));
      await host.close();
    });

    testWidgets('the characters tab fits the smallest window', (tester) async {
      final host = ScriptedHost();
      final session = GameSession(output: host.output, send: host.send);
      await pumpApp(tester, session, seed: 3);
      tester.view.physicalSize = const Size(960, 600);
      await tester.pump();
      await tester.ensureVisible(find.byKey(const Key('characters-edit')));
      await tester.tap(find.byKey(const Key('characters-edit')));
      await tester.pump();
      expect(tester.takeException(), isNull);
      await tester.tap(find.byKey(const Key('character-horse.ventus')));
      await tester.pump();
      expect(tester.takeException(), isNull);
      await host.close();
    });

    testWidgets('the characters tab edits relationships (H4)', (tester) async {
      final host = ScriptedHost()
        ..reply =
            '{"kind":"session.rejected","cmd":"start","reason":"invalid_setup","issues":["x"]}';
      final session = GameSession(output: host.output, send: host.send);
      await pumpApp(tester, session, seed: 3);
      await tester.ensureVisible(find.byKey(const Key('characters-edit')));
      await tester.tap(find.byKey(const Key('characters-edit')));
      await tester.pump();
      // Cassius races; his relationship to Marcus comes from the file.
      expect(find.byKey(const Key('relations')), findsOneWidget);
      final trust = find.byKey(const Key('rel-driver.marcus-trust'));
      await tester.ensureVisible(trust);
      expect(tester.widget<Text>(trust).data, '−2');
      await tester.tap(find.byKey(const Key('rel-driver.marcus-trust-plus')));
      await tester.pump();
      expect(tester.widget<Text>(trust).data, '−1');
      await tester.ensureVisible(find.byKey(const Key('relations')));
      await expectLater(
        find.byType(MaterialApp),
        matchesGoldenFile('goldens/game_light_prestart_relations.png'),
      );
      // A horse has relationships too.
      await tester.tap(find.byKey(const Key('character-horse.ventus')));
      await tester.pump();
      final toCassius = find.byKey(const Key('rel-driver.cassius-affection'));
      await tester.ensureVisible(toCassius);
      expect(tester.widget<Text>(toCassius).data, '+2');
      expect(tester.takeException(), isNull);
      await tester.tap(find.byKey(const Key('prestart-start')));
      for (var i = 0; i < 10; i++) {
        await tester.pump(const Duration(milliseconds: 50));
      }
      final setup = host.sent.single['setup']! as Map<String, Object?>;
      expect(setup['relationships'], [
        {
          'fromId': 'driver.cassius',
          'toId': 'driver.marcus',
          'affection': -2,
          'trust': -1,
          'respect': 1,
        },
      ]);
      await host.close();
    });

    testWidgets('relationships fit the smallest window', (tester) async {
      final host = ScriptedHost();
      final session = GameSession(output: host.output, send: host.send);
      await pumpApp(tester, session, seed: 3);
      tester.view.physicalSize = const Size(960, 600);
      await tester.pump();
      await tester.ensureVisible(find.byKey(const Key('characters-edit')));
      await tester.tap(find.byKey(const Key('characters-edit')));
      await tester.pump();
      await tester.ensureVisible(find.byKey(const Key('relations')));
      await tester.pump();
      expect(tester.takeException(), isNull);
      await host.close();
    });
  });
}
