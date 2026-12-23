// G4 (ADR-0021): player scope — hidden values only for the crews the player
// drives.
import 'package:race_presentation_protocol/race_presentation_protocol.dart';
import 'package:test/test.dart';

import 'protocol_test.dart' show errorOf, snapshotLine;

const _begin =
    '{"kind":"begin","protocol":"race-presentation","schemaVersion":1,'
    '"raceId":"r","scope":"player","tickDurationUs":100000,"track":{"trackId":"t","laps":1,'
    '"sections":[{"sectionId":"s1","kind":"straight","lengthMeters":100,"laneCount":2}]},'
    '"crews":[{"crewId":"a","driverId":"d","horseIds":["h"],"startLane":0,'
    '"controlMode":"player_driver"},{"crewId":"b","driverId":"e","horseIds":["i"],'
    '"startLane":1,"controlMode":"automatic"}]}';

String _snapshot({String aExtra = '', String bExtra = ''}) =>
    '{"kind":"snapshot","revision":1,"tick":1,"status":"running","crews":['
    '{"crewId":"a","lap":1,"sectionId":"s1","progressMeters":1.5,"lateralMeters":0.75,'
    '"speedMps":12,"state":"racing","badges":[]$aExtra},'
    '{"crewId":"b","lap":1,"sectionId":"s1","progressMeters":1.5,"lateralMeters":2.25,'
    '"speedMps":12,"state":"racing","badges":[]$bExtra}]}';

void main() {
  test('player scope is read', () {
    final recording = PresentationRecording.fromLines([
      _begin,
      _snapshot(aExtra: ',"debug":{"driver.stamina":0.9}'),
    ]);
    expect(recording.error, isNull);
    expect(recording.begin!.scope, Scope.player);
    expect(recording.snapshots.single.crews.first.debug, {
      'driver.stamina': 0.9,
    });
    expect(hiddenValuesShown(recording.begin!, 'a'), isTrue);
    expect(hiddenValuesShown(recording.begin!, 'b'), isFalse);
  });

  test('a rival\'s hidden values are refused in player scope', () {
    expect(
      errorOf([_begin, _snapshot(bExtra: ',"debug":{"driver.fear":0.4}')]),
      ProtocolErrorCode.invalidFrame,
    );
  });

  test('public scope still refuses hidden values', () {
    const begin =
        '{"kind":"begin","protocol":"race-presentation","schemaVersion":1,'
        '"raceId":"r","tickDurationUs":100000,"track":{"trackId":"t","laps":1,'
        '"sections":[{"sectionId":"s1","kind":"straight","lengthMeters":100,"laneCount":2}]},'
        '"crews":[{"crewId":"a","driverId":"d","horseIds":["h"],"startLane":0,'
        '"controlMode":"player_driver"}]}';
    expect(
      errorOf([begin, snapshotLine(1, extra: ',"debug":{"x":1}')]),
      ProtocolErrorCode.invalidFrame,
    );
  });
}
