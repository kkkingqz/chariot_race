// H1: tracks built from sections in the pre-start window — the model (a
// random track by default, first and last a straight, two half-circle turns),
// edits, the picture, and the real host accepting and racing what the window
// builds (when build/race-cli is there).
import 'dart:convert';
import 'dart:io';
import 'dart:math' as math;

import 'package:flutter_test/flutter_test.dart';
import 'package:race_presentation_protocol/race_session.dart';
import 'package:race_vector_prepare/race_vector_prepare.dart';
import 'package:race_viewer/game/race_choice.dart';
import 'package:race_viewer/game/track_draft.dart';
import 'package:race_viewer/game/track_preview.dart';

import 'test_support.dart';

RosterSummary _roster() {
  final entry = jsonDecode(
    File('test/data/game_transcript.jsonl').readAsLinesSync().first,
  ) as Map<String, Object?>;
  final hello = (entry['reply']! as List<Object?>).first! as String;
  return (parseSessionMessage(
    jsonDecode(hello) as Map<String, Object?>,
  ) as SessionHello).roster;
}

/// Random edits a player could make in the window.
void _edit(TrackDraft track, math.Random rng) {
  for (var n = rng.nextInt(6); n > 0; n--) {
    final i = rng.nextInt(track.sections.length);
    switch (rng.nextInt(6)) {
      case 0:
        track.insertAfter(
          i,
          DraftKind.values[1 + rng.nextInt(DraftKind.values.length - 1)],
        );
      case 1:
        track.remove(i);
      case 2:
        track.setKind(
          i,
          DraftKind.values[rng.nextInt(DraftKind.values.length)],
        );
      case 3:
        track.setLaneCount(2 + rng.nextInt(5));
      case 4:
        final s = track.sections[i];
        s.lengthMeters = (s.lengthMeters + 10 * (rng.nextInt(5) - 2)).clamp(
          10,
          200,
        );
        s.radiusMeters = (s.radiusMeters + 5 * (rng.nextInt(3) - 1)).clamp(
          15,
          60,
        );
      case 5:
        final s = track.sections[i];
        s.roughness = (1 + rng.nextInt(10)) / 10;
        s.openLanes = 1 + rng.nextInt(math.max(1, track.laneCount - 1));
        s.obstacleLanes = {rng.nextInt(track.laneCount)};
    }
  }
}

void main() {
  group('TrackDraft', () {
    test('a random track keeps the owner\'s rules and closes the loop', () {
      for (var seed = 0; seed < 300; seed++) {
        final track = TrackDraft.random(seed);
        expect(track.problems(), isEmpty, reason: 'seed $seed');
        expect(track.sections.first.kind, DraftKind.straight);
        expect(track.sections.last.kind, DraftKind.straight);
        expect(
          track.sections.where((s) => s.kind == DraftKind.turn),
          hasLength(2),
        );
        expect(track.sidesUneven, isFalse, reason: 'seed $seed');
        expect(track.presetId, isNull);
        expect(track.trackId, 'track.random');
      }
      // The same seed, the same track; another seed, mostly another one.
      expect(
        jsonEncode(TrackDraft.random(5).toJson()),
        jsonEncode(TrackDraft.random(5).toJson()),
      );
      expect(
        {for (var s = 0; s < 20; s++) jsonEncode(TrackDraft.random(s).toJson())}
            .length,
        greaterThan(10),
      );
    });

    test('a half-circle turn is π × radius long; IDs are unique', () {
      final json = TrackDraft.random(3).toJson();
      final sections = (json['sections']! as List<Object?>)
          .cast<Map<String, Object?>>();
      for (final s in sections.where((s) => s['kind'] == 'turn')) {
        expect(
          s['lengthMeters']! as double,
          closeTo(math.pi * (s['innerRadiusMeters']! as double), 0.001),
        );
        expect(s['laneSpacingMeters'], 1.5);
      }
      final ids = [for (final s in sections) s['sectionId']];
      expect(ids.toSet(), hasLength(ids.length));
    });

    test('first, last and the turns stay; edits leave the roster track', () {
      final roster = _roster();
      final choice = RaceChoice.initial(roster, seed: 1, randomTrack: false);
      final track = choice.track!;
      expect(track.presetId, 'track.big_oval');
      expect(
        track.problems(),
        isEmpty,
        reason: 'the roster tracks keep the rules',
      );
      expect(choice.toSetup()['trackId'], 'track.big_oval');
      expect(choice.toSetup().containsKey('track'), isFalse);
      final count = track.sections.length;
      track.remove(0);
      track.remove(count - 1);
      track.remove(1); // A turn.
      track.setKind(0, DraftKind.rough);
      track.setKind(2, DraftKind.turn);
      expect(track.sections, hasLength(count));
      expect(track.presetId, 'track.big_oval', reason: 'nothing changed');
      track.insertAfter(0, DraftKind.narrow);
      expect(track.sections[1].kind, DraftKind.narrow);
      expect(track.presetId, isNull);
      expect(track.name, 'Большой овал (изменена)');
      final setup = choice.toSetup();
      expect(setup.containsKey('trackId'), isFalse);
      expect((setup['track']! as Map)['trackId'], 'track.custom');
      expect(setup['raceId'], 'race.biga.custom');
    });

    test('fewer lanes shrink narrowings and move obstacles in', () {
      final track = TrackDraft.random(1, laneCount: 6)
        ..insertAfter(0, DraftKind.narrow)
        ..insertAfter(0, DraftKind.obstacle);
      track.sections[1].obstacleLanes = {5};
      track.sections[2].openLanes = 5;
      track.setLaneCount(3);
      expect(track.sections[1].obstacleLanes, {0});
      expect(track.sections[2].openLanes, 2);
      expect(track.problems(), isEmpty);
      track.setLaneCount(1);
      expect(track.laneCount, TrackDraft.minLanes);
    });

    test('problems name what is wrong', () {
      final track = TrackDraft.random(2);
      track.sections.first.kind = DraftKind.rough;
      track.sections.last.lengthMeters = 5;
      track.sections.removeWhere((s) => s.kind == DraftKind.turn);
      final problems = track.problems().join('\n');
      expect(problems, contains('первый участок'));
      expect(problems, contains('ровно два поворота'));
      expect(problems, contains('длина'));
    });

    test('roster sections nobody changed are written back as they are', () {
      final draft = TrackDraft.fromRoster('track.odd', 'Odd', 2, 4, [
        {
          'sectionId': 'home',
          'kind': 'straight',
          'lengthMeters': 250.0,
          'laneCount': 3,
        },
        {
          'sectionId': 'q1',
          'kind': 'turn',
          'lengthMeters': 47.12,
          'laneCount': 4,
          'innerRadiusMeters': 30.0,
          'laneSpacingMeters': 1.5,
        },
        {
          'sectionId': 'logs',
          'kind': 'obstacle',
          'lengthMeters': 60.0,
          'laneCount': 4,
          'obstacles': [
            {
              'obstacleId': 'a',
              'atFraction': 0.2,
              'lanes': [0],
            },
            {
              'obstacleId': 'b',
              'atFraction': 0.8,
              'lanes': [3],
            },
          ],
        },
        {
          'sectionId': 'straight.1',
          'kind': 'straight',
          'lengthMeters': 50.0,
          'laneCount': 4,
        },
      ]);
      // Unchanged, it goes by its ID and the host judges it.
      expect(draft.problems(), isEmpty);
      expect(
        draft.sections[1].length,
        47.12,
        reason: 'a quarter turn keeps its length',
      );
      draft.insertAfter(0, DraftKind.rough);
      final sections = (draft.toJson()['sections']! as List<Object?>)
          .cast<Map<String, Object?>>();
      expect(sections[0]['laneCount'], 3);
      expect(sections[0]['lengthMeters'], 250.0);
      expect(sections[3]['obstacles'], hasLength(2));
      final ids = [for (final s in sections) s['sectionId']];
      expect(
        ids.toSet(),
        hasLength(ids.length),
        reason: 'new IDs avoid the roster ones',
      );
      // Edited, the window's rules apply.
      expect(draft.problems(), isNotEmpty);
      draft.sections[3].touch();
      draft.sections[3].obstacleLanes = {1};
      final again = (draft.toJson()['sections']! as List<Object?>)
          .cast<Map<String, Object?>>();
      expect(again[3]['obstacles'], hasLength(1));
    });

    test('a new kind fits the track\'s lanes', () {
      final track = TrackDraft.random(1, laneCount: 2)
        ..insertAfter(0, DraftKind.rough);
      track.sections[1].openLanes = 3;
      track.sections[1].obstacleLanes = {3};
      track.setKind(1, DraftKind.narrow);
      expect(track.sections[1].openLanes, 1);
      track.setKind(1, DraftKind.obstacle);
      expect(track.sections[1].obstacleLanes, {0});
      expect(track.problems(), isEmpty);
    });

    test('the picture is drawn for random and edited tracks', () {
      final content = VectorContent(glyphs: loadArenaFromDesign());
      final rng = math.Random(7);
      for (var seed = 0; seed < 40; seed++) {
        final track = TrackDraft.random(seed);
        _edit(track, rng);
        if (track.problems().isNotEmpty) continue;
        final frame = TrackPreview.prepare(track, content);
        expect(frame, isNotNull, reason: 'seed $seed');
        expect(frame!.bounds.width, greaterThan(0));
      }
    });
  });

  // The real host accepts what the window builds, and the race finishes.
  final cli = File('../../../build/race-cli');
  final rosterFile = File('../../../fixtures/roster/default_roster.json5');
  const relationsFile = '../../../fixtures/roster/default_relations.json5';
  test('race-cli builds and runs random and edited tracks', () {
    final roster = _roster();
    final dir = Directory.systemTemp.createTempSync('h1_tracks');
    addTearDown(() => dir.deleteSync(recursive: true));
    final rng = math.Random(11);
    var built = 0;
    for (var seed = 0; seed < 80; seed++) {
      // Nobody waits for the player: `race-cli run` has no commands.
      final choice = RaceChoice.initial(roster, seed: seed)..togglePlayer(0);
      if (seed.isOdd) _edit(choice.track!, rng);
      if (seed % 3 == 0) {
        // The window's relationship and character edits (H3, H4) pass the
        // host's checks too: a roster pair set to 0 0 0, a new pair, values.
        final racing = choice.racing.toList();
        for (final pair in roster.relations.keys) {
          if (racing.contains(pair.$1) && racing.contains(pair.$2)) {
            choice.setRelation(pair.$1, pair.$2, Relation.none);
          }
        }
        final from = racing[rng.nextInt(racing.length)];
        final to = racing[(racing.indexOf(from) + 1) % racing.length];
        choice.setRelation(
          from,
          to,
          Relation(
            affection: rng.nextInt(7) - 3,
            trust: rng.nextInt(7) - 3,
            respect: rng.nextInt(7) - 3,
          ),
        );
        choice.edit(from, (v) {
          v.attributes['will'] = 1 + rng.nextInt(6);
          v.worldview = v.worldview.copyWith(rules: 'chaotic');
        });
      }
      if (choice.problems().isNotEmpty) continue;
      final setup = File('${dir.path}/setup_$seed.json')
        ..writeAsStringSync(jsonEncode(choice.toSetup()));
      final input = '${dir.path}/input_$seed.json';
      final build = Process.runSync(cli.path, [
        'build',
        rosterFile.path,
        setup.path,
        '--relations',
        relationsFile,
        '--out',
        input,
      ]);
      expect(
        build.exitCode,
        0,
        reason: '${build.stderr}\n${setup.readAsStringSync()}',
      );
      final run = Process.runSync(cli.path, [
        'run',
        input,
        '--rules',
        '../../../fixtures/rules/baseline.json',
        '--policy',
        'utility',
      ]);
      expect(run.exitCode, 0, reason: 'seed $seed ${run.stderr}');
      built++;
    }
    expect(built, greaterThan(60));
  }, skip: cli.existsSync() ? false : 'build/race-cli is not built');
}
