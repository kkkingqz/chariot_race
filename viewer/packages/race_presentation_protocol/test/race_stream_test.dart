import 'dart:io';

import 'package:race_presentation_protocol/race_presentation_protocol.dart';
import 'package:test/test.dart';

import 'protocol_test.dart' show beginLine, errorOf, snapshotLine;

/// A real race written by `race-cli present` (stage V6, debug scope).
final raceFile = File('../../../fixtures/presentation/oval_race.jsonl');

void main() {
  group('race written by race-cli present', () {
    late PresentationRecording race;
    setUpAll(
      () => race = PresentationRecording.fromBytes(raceFile.readAsBytesSync()),
    );

    test('reads to its end without errors', () {
      expect(race.error, isNull);
      expect(race.end?.reason, EndReason.completed);
      expect(race.begin!.scope, Scope.debug);
    });

    test('begin carries the lane model geometry', () {
      final track = race.begin!.track;
      expect(track.laneCount, 4);
      expect(track.lanes, 4);
      final turn = track.sections.firstWhere((s) => s.kind == SectionKind.turn);
      expect(turn.innerRadiusMeters, 30);
      expect(turn.laneSpacingMeters, 1.5);
      expect(track.laneSpacingMeters, 1.5);
    });

    test('crews carry lanes, the grid stands behind the line', () {
      final crews = race.snapshots.expand((s) => s.crews).toList();
      expect(crews.every((c) => c.lane != null), isTrue);
      expect(crews.any((c) => c.progressMeters < 0), isTrue);
      expect(crews.any((c) => c.targetLane != null), isTrue);
      expect(crews.first.debug?['driver.stamina'], isA<num>());
    });
  });

  group('lane fields are checked', () {
    String withLanes(String crewExtra) => snapshotLine(1, extra: crewExtra);
    final begin = beginLine.replaceFirst(
      '"laneCount":2}]}',
      '"laneCount":2}],"laneCount":2}',
    );

    test('lane must exist on the track', () {
      expect(errorOf([begin, withLanes(',"lane":1')]), isNull);
      expect(
        errorOf([begin, withLanes(',"lane":2')]),
        ProtocolErrorCode.invalidFrame,
      );
    });

    test('target lane needs a lane, a change needs a target', () {
      expect(
        errorOf([begin, withLanes(',"targetLane":1')]),
        ProtocolErrorCode.invalidFrame,
      );
      expect(
        errorOf([begin, withLanes(',"lane":0,"laneChange":0.5')]),
        ProtocolErrorCode.invalidFrame,
      );
      expect(
        errorOf([
          begin,
          withLanes(',"lane":0,"targetLane":1,"laneChange":0.5'),
        ]),
        isNull,
      );
    });

    test('a section cannot open more lanes than the track has', () {
      final wide = beginLine.replaceFirst(
        '"laneCount":2}]}',
        '"laneCount":2}],"laneCount":1}',
      );
      expect(errorOf([wide]), ProtocolErrorCode.invalidFrame);
    });

    test('negative progress is allowed for the start grid', () {
      final grid = snapshotLine(1)
          .replaceFirst('"progressMeters":1.5', '"progressMeters":-4');
      expect(errorOf([beginLine, grid]), isNull);
    });

    test('debug values are numbers, strings or booleans', () {
      final debugBegin = beginLine.replaceFirst(
        '"tickDurationUs"',
        '"scope":"debug","tickDurationUs"',
      );
      expect(
        errorOf([debugBegin, withLanes(',"debug":{"a":1,"b":"x","c":true}')]),
        isNull,
      );
      expect(
        errorOf([debugBegin, withLanes(',"debug":{"a":[1]}')]),
        ProtocolErrorCode.invalidFrame,
      );
    });
  });
}
