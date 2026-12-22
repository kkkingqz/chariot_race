import 'dart:convert';
import 'dart:io';
import 'dart:typed_data';

import 'package:race_presentation_protocol/race_presentation_protocol.dart';
import 'package:test/test.dart';

/// The same golden stream the C++ test writes (fixtures/presentation).
final demoFile = File('../../../fixtures/presentation/scripted_demo.jsonl');

const beginLine =
    '{"kind":"begin","protocol":"race-presentation","schemaVersion":1,'
    '"raceId":"r","tickDurationUs":100000,"track":{"trackId":"t","laps":1,'
    '"sections":[{"sectionId":"s1","kind":"straight","lengthMeters":100,"laneCount":2}]},'
    '"crews":[{"crewId":"a","driverId":"d","horseIds":["h"],"startLane":0,'
    '"controlMode":"automatic"}]}';

String snapshotLine(int revision, {String crew = 'a', String extra = ''}) =>
    '{"kind":"snapshot","revision":$revision,"tick":$revision,"status":"running",'
    '"crews":[{"crewId":"$crew","lap":1,"sectionId":"s1","progressMeters":1.5,'
    '"lateralMeters":0.75,"speedMps":12,"state":"racing","badges":[]$extra}]}';

String effectLine(int sequence, {String subject = 'a'}) =>
    '{"kind":"effect","sequence":$sequence,"effectId":"contact","tick":1,'
    '"subjects":["$subject"]}';

ProtocolErrorCode? errorOf(List<String> lines) {
  final reader = PresentationStreamReader();
  try {
    for (final line in lines) {
      reader.readLine(line);
    }
  } on ProtocolException catch (error) {
    return error.code;
  }
  return null;
}

void main() {
  group('demo fixture written by race-cli', () {
    late PresentationRecording recording;

    setUpAll(() {
      recording = PresentationRecording.fromLines(
        const LineSplitter().convert(demoFile.readAsStringSync()),
      );
    });

    test('reads without errors and ends', () {
      expect(recording.error, isNull);
      expect(recording.ok, isTrue);
      expect(recording.truncated, isFalse);
      expect(recording.end?.reason, EndReason.completed);
      expect(recording.dropped, 0);
    });

    test('has the expected frames', () {
      final begin = recording.begin!;
      expect(begin.raceId, 'demo.race');
      expect(begin.track.lapLengthMeters, 320);
      expect(begin.track.raceLengthMeters, 640);
      expect(begin.crews.map((c) => c.crewId), ['crew.1', 'crew.2']);
      expect(begin.crews.every((c) => c.category == 2), isTrue);
      expect(recording.snapshots, hasLength(110));
      expect(recording.effects.map((e) => e.effectId), [
        'started',
        'pass_completed',
        'finish_crossed',
        'finish_crossed',
        'completed',
      ]);
    });

    test('final snapshot holds the official places', () {
      final last = recording.snapshots.last;
      expect(last.status, SessionStatus.completed);
      expect(last.crews.map((c) => c.place), [2, 1]);
      expect(last.crews.every((c) => c.progressMeters == 640), isTrue);
    });
  });

  group('frame line decoder', () {
    List<String> decode(List<String> chunks, {int max = defaultMaxFrameBytes}) {
      final decoder = FrameLineDecoder(maxFrameBytes: max);
      final lines = <String>[];
      for (final chunk in chunks) {
        decoder.addChunk(
          Uint8List.fromList(utf8.encode(chunk)),
          onLine: lines.add,
        );
      }
      return lines;
    }

    test('joins a line split across chunks and accepts CRLF', () {
      expect(decode(['{"a"', ':1}\r', '\n{"b":2}\n']), ['{"a":1}', '{"b":2}']);
    });

    test('keeps UTF-8 split across chunks', () {
      final bytes = utf8.encode('"Колесница"\n');
      final decoder = FrameLineDecoder();
      final lines = <String>[];
      decoder.addChunk(
        Uint8List.fromList(bytes.sublist(0, 4)),
        onLine: lines.add,
      );
      decoder.addChunk(Uint8List.fromList(bytes.sublist(4)), onLine: lines.add);
      expect(lines, ['"Колесница"']);
    });

    test('rejects a frame over the limit before the line ends', () {
      expect(
        () => decode(['x' * 11], max: 10),
        throwsA(isA<FrameTooLargeException>()),
      );
    });
  });

  group('reader rules', () {
    test('accepts a minimal stream', () {
      expect(
        errorOf([
          beginLine,
          snapshotLine(1),
          effectLine(1),
          '{"kind":"end","reason":"stopped"}',
        ]),
        isNull,
      );
    });

    test('malformed line', () {
      expect(errorOf(['{not json']), ProtocolErrorCode.malformedFrame);
      expect(errorOf(['[1,2]']), ProtocolErrorCode.malformedFrame);
    });

    test('first frame must be begin', () {
      expect(errorOf([snapshotLine(1)]), ProtocolErrorCode.missingBegin);
      expect(
        errorOf(['{"kind":"snapshot"}']),
        ProtocolErrorCode.missingBegin,
        reason: 'order is reported before the shape of the same line',
      );
    });

    test('unsupported version', () {
      expect(
        errorOf([
          beginLine.replaceFirst('"schemaVersion":1', '"schemaVersion":2'),
        ]),
        ProtocolErrorCode.unsupportedVersion,
      );
      expect(
        errorOf([beginLine.replaceFirst('race-presentation', 'other')]),
        ProtocolErrorCode.unsupportedVersion,
      );
    });

    test('unknown frame kind', () {
      expect(
        errorOf([beginLine, '{"kind":"camera"}']),
        ProtocolErrorCode.unknownFrameKind,
      );
    });

    test('missing field or wrong type names the field', () {
      final reader = PresentationStreamReader()..readLine(beginLine);
      expect(
        () => reader.readLine(
          snapshotLine(1).replaceFirst('"lap":1', '"lap":"1"'),
        ),
        throwsA(
          isA<ProtocolException>()
              .having((e) => e.code, 'code', ProtocolErrorCode.invalidFrame)
              .having((e) => e.field, 'field', 'crews[0].lap'),
        ),
      );
    });

    test('integers above 2^53 - 1 are refused', () {
      expect(
        errorOf([beginLine, snapshotLine(9007199254740992)]),
        ProtocolErrorCode.invalidFrame,
      );
    });

    test('unknown optional fields are ignored', () {
      expect(
        errorOf([beginLine, snapshotLine(1, extra: ',"colour":"red"')]),
        isNull,
      );
    });

    test('snapshot must list the crews of begin', () {
      expect(
        errorOf([beginLine, snapshotLine(1, crew: 'b')]),
        ProtocolErrorCode.invalidFrame,
      );
    });

    test('debug values only in debug scope', () {
      expect(
        errorOf([beginLine, snapshotLine(1, extra: ',"debug":{"fear":3}')]),
        ProtocolErrorCode.invalidFrame,
      );
      final debugBegin = beginLine.replaceFirst(
        '"raceId"',
        '"scope":"debug","raceId"',
      );
      expect(
        errorOf([debugBegin, snapshotLine(1, extra: ',"debug":{"fear":3}')]),
        isNull,
      );
    });

    test('stale revision and sequence are dropped, not errors', () {
      final reader = PresentationStreamReader()..readLine(beginLine);
      expect(reader.readLine(snapshotLine(5)), isA<FrameAccepted>());
      expect(
        reader.readLine(snapshotLine(5)),
        isA<FrameDropped>().having(
          (e) => e.reason,
          'reason',
          DropReason.staleRevision,
        ),
      );
      expect(reader.readLine(effectLine(3)), isA<FrameAccepted>());
      expect(
        reader.readLine(effectLine(2)),
        isA<FrameDropped>().having(
          (e) => e.reason,
          'reason',
          DropReason.staleSequence,
        ),
      );
    });

    test('effect with an unknown crew is dropped', () {
      final reader = PresentationStreamReader()..readLine(beginLine);
      expect(
        reader.readLine(effectLine(1, subject: 'ghost')),
        isA<FrameDropped>().having(
          (e) => e.reason,
          'reason',
          DropReason.unknownCrew,
        ),
      );
    });

    test('frame after end and second begin are order errors', () {
      expect(
        errorOf([
          beginLine,
          '{"kind":"end","reason":"completed"}',
          snapshotLine(1),
        ]),
        ProtocolErrorCode.invalidOrder,
      );
      expect(errorOf([beginLine, beginLine]), ProtocolErrorCode.invalidOrder);
    });

    test('first error is terminal', () {
      final reader = PresentationStreamReader();
      expect(
        () => reader.readLine(snapshotLine(1)),
        throwsA(isA<ProtocolException>()),
      );
      expect(
        () => reader.readLine(beginLine),
        throwsA(isA<ProtocolException>()),
      );
    });

    test('stream without end is truncated', () {
      final recording = PresentationRecording.fromLines([
        beginLine,
        snapshotLine(1),
      ]);
      expect(recording.truncated, isTrue);
      expect(recording.snapshots, hasLength(1));
    });
  });

  group('section surfaces (ADR-0018)', () {
    String begin(String sectionExtra) =>
        '{"kind":"begin","protocol":"race-presentation","schemaVersion":1,'
        '"raceId":"r","tickDurationUs":100000,"track":{"trackId":"t","laps":1,'
        '"sections":[{"sectionId":"s1","kind":"obstacle","lengthMeters":100,"laneCount":2$sectionExtra}]},'
        '"crews":[{"crewId":"a","driverId":"d","horseIds":["h"],"startLane":0,'
        '"controlMode":"automatic"}]}';

    test('roughness and obstacles are read', () {
      final reader = PresentationStreamReader();
      reader.readLine(
        begin(
          ',"roughness":0.4,"obstacles":[{"obstacleId":"log","atFraction":0.25,"lanes":[0,1]}]',
        ),
      );
      final section = reader.begin!.track.sections.single;
      expect(section.roughness, 0.4);
      expect(section.obstacles.single.obstacleId, 'log');
      expect(section.obstacles.single.atFraction, 0.25);
      expect(section.obstacles.single.lanes, [0, 1]);
    });

    test('roughness 0 counts as none', () {
      final reader = PresentationStreamReader();
      reader.readLine(begin(',"roughness":0'));
      expect(reader.begin!.track.sections.single.roughness, isNull);
    });

    test('older streams have no surfaces', () {
      final reader = PresentationStreamReader();
      reader.readLine(begin(''));
      final section = reader.begin!.track.sections.single;
      expect(section.roughness, isNull);
      expect(section.obstacles, isEmpty);
    });

    test('bad surfaces are refused', () {
      for (final extra in [
        ',"roughness":1.5',
        ',"roughness":-0.1',
        ',"obstacles":[{"obstacleId":"o","atFraction":2,"lanes":[0]}]',
        ',"obstacles":[{"obstacleId":"o","atFraction":0.5,"lanes":[2]}]',
        ',"obstacles":[{"obstacleId":"o","atFraction":0.5,"lanes":[0,0]}]',
        ',"obstacles":[{"obstacleId":"o","atFraction":0.5,"lanes":[]}]',
        ',"obstacles":[{"obstacleId":"o","atFraction":0.5,"lanes":[-1]}]',
        ',"obstacles":[{"obstacleId":"o","atFraction":0.5,"lanes":[0]},'
            '{"obstacleId":"o","atFraction":0.6,"lanes":[1]}]',
      ]) {
        expect(
          errorOf([begin(extra)]),
          ProtocolErrorCode.invalidFrame,
          reason: extra,
        );
      }
    });
  });
}
