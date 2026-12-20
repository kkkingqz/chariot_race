import 'dart:async';
import 'dart:convert';
import 'dart:io';
import 'dart:math' as math;

import 'package:race_presentation_protocol/race_presentation_protocol.dart';
import 'package:test/test.dart';

final demoBytes = File('../../../fixtures/presentation/scripted_demo.jsonl')
    .readAsBytesSync();

/// Splits [bytes] into chunks of random sizes, as a pipe would deliver them.
Stream<List<int>> chunked(List<int> bytes, int seed) async* {
  final random = math.Random(seed);
  var at = 0;
  while (at < bytes.length) {
    final size = math.min(bytes.length - at, 1 + random.nextInt(700));
    yield bytes.sublist(at, at + size);
    at += size;
    await Future<void>.delayed(Duration.zero);
  }
}

Future<void> settle(LiveRecording recording) async {
  final done = Completer<void>();
  void check() {
    if (!recording.live && !done.isCompleted) done.complete();
  }

  recording.addListener(check);
  check();
  await done.future.timeout(const Duration(seconds: 10));
  recording.removeListener(check);
}

void main() {
  final whole = PresentationRecording.fromLines(
    const LineSplitter().convert(utf8.decode(demoBytes)),
  );

  test(
    'chunked live reading gives the same frames as reading the whole file',
    () async {
      for (final seed in [1, 2, 3]) {
        final live = LiveRecording.listen(chunked(demoBytes, seed));
        await settle(live);
        expect(live.error, isNull);
        expect(live.end?.reason, EndReason.completed);
        expect(live.truncated, isFalse);
        expect(
          live.snapshots.map((s) => s.revision),
          whole.snapshots.map((s) => s.revision),
        );
        expect(
          live.effects.map((e) => e.sequence),
          whole.effects.map((e) => e.sequence),
        );
        expect(live.begin?.raceId, whole.begin?.raceId);
      }
    },
  );

  test('frames become visible while the stream is still live', () async {
    final source = StreamController<List<int>>();
    final live = LiveRecording.listen(source.stream);
    final lines = const LineSplitter().convert(utf8.decode(demoBytes));
    source.add(utf8.encode('${lines[0]}\n${lines[1]}\n'));
    await Future<void>.delayed(Duration.zero);
    expect(live.live, isTrue);
    expect(live.begin, isNotNull);
    expect(live.snapshots, hasLength(1));
    var notified = 0;
    live.addListener(() => notified++);
    source.add(
      utf8.encode('${lines[2]}\n${lines[3]}'),
    ); // Second line unfinished.
    await Future<void>.delayed(Duration.zero);
    expect(notified, 1);
    expect(live.effects, hasLength(1));
    expect(live.snapshots, hasLength(1));
    await source.close();
    await Future<void>.delayed(Duration.zero);
    expect(live.live, isFalse);
    expect(live.truncated, isTrue);
  });

  test('an error stops reading but keeps what was read', () async {
    final source = StreamController<List<int>>();
    final live = LiveRecording.listen(source.stream);
    final lines = const LineSplitter().convert(utf8.decode(demoBytes));
    source.add(
      utf8.encode('${lines[0]}\n${lines[1]}\n{"kind":"camera"}\n${lines[3]}\n'),
    );
    await Future<void>.delayed(Duration.zero);
    expect(live.error?.code, ProtocolErrorCode.unknownFrameKind);
    expect(live.live, isFalse);
    expect(live.snapshots, hasLength(1));
    await source.close();
  });

  test('closing stops reading without an error', () async {
    final source = StreamController<List<int>>();
    final live = LiveRecording.listen(source.stream);
    await live.close();
    expect(live.live, isFalse);
    expect(live.error, isNull);
    await source.close();
  });
}
