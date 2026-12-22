import 'dart:async';
import 'dart:convert';
import 'dart:io';

import 'package:race_presentation_protocol/race_presentation_protocol.dart';
import 'package:test/test.dart';

import 'protocol_test.dart'
    show beginLine, demoFile, effectLine, errorOf, snapshotLine;

/// Begin with a replaced fragment, for one-field checks.
String beginWith(String from, String to) {
  expect(beginLine, contains(from));
  return beginLine.replaceFirst(from, to);
}

void main() {
  group('file bytes', () {
    final demo = demoFile.readAsBytesSync();

    test('the golden file reads the same as its lines', () {
      final recording = PresentationRecording.fromBytes(demo);
      expect(recording.error, isNull);
      expect(recording.end?.reason, EndReason.completed);
      expect(recording.snapshots, hasLength(110));
      expect(recording.truncated, isFalse);
    });

    test('a file cut after a whole line is truncated, not an error', () {
      final lines = const LineSplitter().convert(utf8.decode(demo));
      final cut = utf8.encode('${lines.take(10).join('\n')}\n');
      final recording = PresentationRecording.fromBytes(cut);
      expect(recording.error, isNull);
      expect(recording.truncated, isTrue);
      expect(recording.snapshots, isNotEmpty);
    });

    test('a file cut inside its last line is truncated', () {
      final cut = demo.sublist(0, demo.length ~/ 2);
      final recording = PresentationRecording.fromBytes(cut);
      expect(recording.error, isNull);
      expect(recording.truncated, isTrue);
    });

    test('a whole last frame without a newline is read', () {
      final text = utf8.decode(demo).trimRight();
      final recording = PresentationRecording.fromBytes(utf8.encode(text));
      expect(recording.error, isNull);
      expect(recording.end?.reason, EndReason.completed);
    });

    test('a leading UTF-8 BOM is skipped', () {
      final recording = PresentationRecording.fromBytes([
        0xEF,
        0xBB,
        0xBF,
        ...demo,
      ]);
      expect(recording.error, isNull);
      expect(recording.end, isNotNull);
    });

    test('the 1 MiB frame limit holds for files too', () {
      final big = utf8.encode(
        '$beginLine\n${' ' * (defaultMaxFrameBytes + 1)}\n',
      );
      final recording = PresentationRecording.fromBytes(big);
      expect(recording.error?.code, ProtocolErrorCode.frameTooLarge);
    });

    test('a line that is not a frame is still an error', () {
      final recording = PresentationRecording.fromBytes(
        utf8.encode('$beginLine\nnot json\n${snapshotLine(1)}\n'),
      );
      expect(recording.error?.code, ProtocolErrorCode.malformedFrame);
    });
  });

  group('same result for files and live streams', () {
    final demo = demoFile.readAsBytesSync();
    final extra = utf8.encode('${snapshotLine(9999)}\n');

    Future<LiveRecording> live(List<List<int>> chunks) async {
      final source = StreamController<List<int>>();
      final recording = LiveRecording.listen(source.stream);
      for (final chunk in chunks) {
        source.add(chunk);
        await Future<void>.delayed(Duration.zero);
      }
      await source.close();
      await Future<void>.delayed(Duration.zero);
      return recording;
    }

    test('a frame after end is an order error however it is chunked', () async {
      final file = PresentationRecording.fromBytes([...demo, ...extra]);
      expect(file.error?.code, ProtocolErrorCode.invalidOrder);
      final split = await live([demo, extra]);
      expect(split.error?.code, ProtocolErrorCode.invalidOrder);
      final whole = await live([
        [...demo, ...extra],
      ]);
      expect(whole.error?.code, ProtocolErrorCode.invalidOrder);
    });

    test('blank lines are skipped anywhere', () {
      final text = '$beginLine\n\n${snapshotLine(1)}\r\n \n';
      final recording = PresentationRecording.fromBytes(utf8.encode(text));
      expect(recording.error, isNull);
      expect(recording.snapshots, hasLength(1));
      expect(recording.truncated, isTrue);
    });

    test('a cut line after end, without a newline, is an order error', () {
      final recording = PresentationRecording.fromBytes([
        ...demo,
        ...utf8.encode('{"kind":"snap'),
      ]);
      expect(recording.error?.code, ProtocolErrorCode.invalidOrder);
    });

    test('an unparsable last line without a newline counts as cut', () {
      final recording = PresentationRecording.fromBytes(
        utf8.encode('$beginLine\n${snapshotLine(1)}\n{"kind":"snap'),
      );
      expect(recording.error, isNull);
      expect(recording.truncated, isTrue);
    });
  });

  group('reader matches writer and schema', () {
    test('duplicate section is refused', () {
      final line = beginWith(
        '"laneCount":2}]',
        '"laneCount":2},{"sectionId":"s1","kind":"turn","lengthMeters":50,"laneCount":2}]',
      );
      expect(errorOf([line]), ProtocolErrorCode.invalidFrame);
    });

    test('duplicate badge and duplicate horse are refused', () {
      expect(
        errorOf([
          beginLine,
          snapshotLine(1)
              .replaceFirst('"badges":[]', '"badges":["contact","contact"]'),
        ]),
        ProtocolErrorCode.invalidFrame,
      );
      expect(
        errorOf([beginWith('"horseIds":["h"]', '"horseIds":["h","h"]')]),
        ProtocolErrorCode.invalidFrame,
      );
    });

    test('start lane must exist in the first section', () {
      expect(
        errorOf([beginWith('"startLane":0', '"startLane":2')]),
        ProtocolErrorCode.invalidFrame,
      );
      expect(errorOf([beginWith('"startLane":0', '"startLane":1')]), isNull);
    });

    test('an integral number written as 5.0 is an integer', () {
      final line = snapshotLine(5)
          .replaceFirst('"revision":5', '"revision":5.0');
      expect(errorOf([beginLine, line]), isNull);
      expect(
        errorOf([
          beginLine,
          snapshotLine(5).replaceFirst('"revision":5', '"revision":5.5'),
        ]),
        ProtocolErrorCode.invalidFrame,
      );
    });

    test('a present null is refused like the schema does', () {
      final line = beginWith(
        '"tickDurationUs"',
        '"scope":null,"tickDurationUs"',
      );
      expect(errorOf([line]), ProtocolErrorCode.invalidFrame);
      expect(
        errorOf([beginLine, snapshotLine(1, extra: ',"place":null')]),
        ProtocolErrorCode.invalidFrame,
      );
    });

    test('crews are ordered by UTF-8 bytes', () {
      // U+FF5E is before U+1F600 in UTF-8, after it in UTF-16 code units.
      String crews(String first, String second) => beginWith(
        '"crews":[{"crewId":"a","driverId":"d","horseIds":["h"],"startLane":0,"controlMode":"automatic"}]',
        '"crews":['
            '{"crewId":"$first","driverId":"d","horseIds":["h"],"startLane":0,"controlMode":"automatic"},'
            '{"crewId":"$second","driverId":"d","horseIds":["h"],"startLane":0,"controlMode":"automatic"}]',
      );
      expect(compareUtf8('\uFF5E', '\u{1F600}'), lessThan(0));
      expect('\uFF5E'.compareTo('\u{1F600}'), greaterThan(0));
      expect(errorOf([crews('\uFF5E', '\u{1F600}')]), isNull);
      expect(
        errorOf([crews('\u{1F600}', '\uFF5E')]),
        ProtocolErrorCode.invalidFrame,
      );
    });

    test('a second begin is an order error whatever its version', () {
      final wrongVersion = beginLine.replaceFirst(
        '"schemaVersion":1',
        '"schemaVersion":2',
      );
      expect(
        errorOf([beginLine, wrongVersion]),
        ProtocolErrorCode.invalidOrder,
      );
    });

    test('snapshot tick must not go back', () {
      final back = snapshotLine(9).replaceFirst('"tick":9', '"tick":3');
      expect(
        errorOf([beginLine, snapshotLine(5), back]),
        ProtocolErrorCode.invalidOrder,
      );
      final same = snapshotLine(6).replaceFirst('"tick":6', '"tick":5');
      expect(errorOf([beginLine, snapshotLine(5), same]), isNull);
    });

    test('lap must not exceed track laps', () {
      expect(
        errorOf([
          beginLine,
          snapshotLine(1).replaceFirst('"lap":1', '"lap":2'),
        ]),
        ProtocolErrorCode.invalidFrame,
      );
    });
  });

  test('effect helper still parses', () {
    expect(errorOf([beginLine, effectLine(1)]), isNull);
  });

  test(
    'demo file exists',
    () => expect(File(demoFile.path).existsSync(), isTrue),
  );
}
