// G4: the game window's own logic — the quick setup from a roster, the
// running order and positions, log texts.
import 'dart:convert';
import 'dart:io';

import 'package:flutter_test/flutter_test.dart';
import 'package:race_presentation_protocol/race_presentation_protocol.dart';
import 'package:race_presentation_protocol/race_session.dart';
import 'package:race_viewer/game/crew_panels.dart';
import 'package:race_viewer/game/game_texts.dart';
import 'package:race_viewer/game/quick_setup.dart';

RosterSummary _roster() {
  final hello = jsonDecode(
    File('test/data/game_transcript.jsonl').readAsLinesSync().first,
  ) as Map<String, Object?>;
  final line = (hello['reply']! as List<Object?>).first! as String;
  return (parseSessionMessage(
    jsonDecode(line) as Map<String, Object?>,
  ) as SessionHello).roster;
}

PresentationBegin _begin() {
  final line = File('test/data/game_transcript.jsonl').readAsLinesSync()[1];
  final reply =
      (jsonDecode(line) as Map<String, Object?>)['reply']! as List<Object?>;
  return PresentationRecording.fromLines([reply[1]! as String]).begin!;
}

CrewPresentation _crew(
  String id,
  double progress, {
  CrewState state = CrewState.racing,
  int? place,
}) => CrewPresentation(
  crewId: id,
  lap: 1,
  sectionId: 'straight.home',
  progressMeters: progress,
  lateralMeters: 0,
  speedMps: 10,
  state: state,
  badges: const [],
  place: place,
);

PresentationSnapshot _snapshot(List<CrewPresentation> crews) =>
    PresentationSnapshot(
      revision: 1,
      tick: 1,
      status: SessionStatus.running,
      crews: crews,
    );

void main() {
  test('quick setup: bigas, six crews, the player drives the first', () {
    final roster = _roster();
    final setup = quickSetup(roster, seed: 3)!;
    expect(setup['kind'], 'race-setup');
    expect(setup['raceTypeId'], 'race.biga');
    expect(setup['trackId'], roster.tracks.first.trackId);
    expect(setup['seed'], 3);
    final crews = (setup['crews']! as List<Object?>)
        .cast<Map<String, Object?>>();
    expect(crews, hasLength(6));
    expect(crews.first['controlMode'], 'player_driver');
    expect(crews.skip(1).every((c) => !c.containsKey('controlMode')), isTrue);
    expect(
      crews.every((c) => (c['horseIds']! as List<Object?>).length == 2),
      isTrue,
    );
    final horses = crews.expand((c) => c['horseIds']! as List<Object?>).toSet();
    expect(horses, hasLength(12), reason: 'no horse in two crews');
  });

  test('quick setup needs a race type, a track and one full crew', () {
    final empty = RosterSummary(
      rosterId: 'r',
      drivers: const [],
      horses: const [],
      chariots: const [],
      tracks: const [],
      raceTypes: const [],
      raw: const {},
    );
    expect(quickSetup(empty), isNull);
  });

  test(
    'running order: finished in finish order, racing by distance, then out',
    () {
      final names = RaceNames(_begin(), _roster(), const ['crew.cassius'])
        ..finishOrder = ['crew.titus', 'crew.marcus'];
      final snapshot = _snapshot([
        _crew('crew.cassius', 100),
        _crew('crew.marcus', 400, state: CrewState.finished),
        _crew('crew.titus', 390, state: CrewState.finished),
        _crew('crew.gaius', 150),
        _crew('crew.lucius', 300, state: CrewState.dnf),
      ]);
      expect(names.ordered(snapshot).map((c) => c.crewId), [
        'crew.titus',
        'crew.marcus',
        'crew.gaius',
        'crew.cassius',
        'crew.lucius',
      ]);
      expect(names.positionOf(snapshot, 'crew.cassius'), 4);
      expect(names.positionOf(snapshot, 'crew.lucius'), isNull);
      expect(names.crew('crew.cassius'), 'Кассий');
      expect(names.isPlayer('crew.cassius'), isTrue);
    },
  );

  test('final places win once the race gives them', () {
    final names = RaceNames(_begin(), _roster(), const []);
    final snapshot = _snapshot([
      _crew('crew.cassius', 100, state: CrewState.finished, place: 2),
      _crew('crew.marcus', 90, state: CrewState.finished, place: 1),
    ]);
    expect(names.ordered(snapshot).map((c) => c.crewId), [
      'crew.marcus',
      'crew.cassius',
    ]);
    expect(names.positionOf(snapshot, 'crew.cassius'), 2);
  });

  test('log texts name the crews and skip what the map shows', () {
    String name(String id) => id.toUpperCase();
    PresentationEffect effect(String id, List<String> subjects) =>
        PresentationEffect(
          sequence: 1,
          effectId: id,
          tick: 1,
          subjects: subjects,
        );
    expect(
      GameTexts.effect(effect('pass_completed', ['a', 'b']), name),
      'Обгон: A → B',
    );
    expect(
      GameTexts.effect(effect('contact', ['a', 'b']), name),
      'Контакт: A и B',
    );
    expect(
      GameTexts.effect(effect('lane_change_started', ['a']), name),
      isNull,
    );
    expect(GameTexts.action('accelerate'), 'Ускориться');
    expect(GameTexts.action('new_action'), 'new_action');
  });
}
