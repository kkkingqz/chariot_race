import 'dart:async';
import 'dart:io';
import 'dart:typed_data';

import 'package:flutter_test/flutter_test.dart';
import 'package:race_presentation_protocol/race_presentation_protocol.dart';
import 'package:race_viewer/app.dart';
import 'package:race_viewer/main.dart';

import 'test_support.dart';

Future<ByteData> _noDemo() async => throw StateError('demo not used');

void main() {
  final glyphs = loadArenaFromDesign();

  group('opening the source never throws', () {
    test('a missing file becomes a message', () async {
      final source = await openSource(['/no/such/file.jsonl'], demo: _noDemo);
      expect(source.problem, contains('/no/such/file.jsonl'));
      expect(source.recording.begin, isNull);
    });

    test('a host that cannot start becomes a message', () async {
      final source = await openSource([
        '--run',
        '/no/such/host',
      ], demo: _noDemo);
      expect(source.problem, contains('/no/such/host'));
    });

    test('--run without a host and an unknown flag become messages', () async {
      expect(
        (await openSource(['--run'], demo: _noDemo)).problem,
        contains('Не указан хост'),
      );
      expect(
        (await openSource(['--pace'], demo: _noDemo)).problem,
        contains('Неизвестный ключ'),
      );
    });

    test('a file cut after a whole line reads as truncated', () async {
      final lines = File(goldenStream).readAsLinesSync();
      final dir = Directory.systemTemp.createTempSync('race_viewer');
      final file = File('${dir.path}/cut.jsonl')
        ..writeAsStringSync('${lines.take(10).join('\n')}\n');
      final source = await openSource([file.path], demo: _noDemo);
      dir.deleteSync(recursive: true);
      expect(source.problem, isNull);
      expect(source.recording.error, isNull);
      expect(source.recording.truncated, isTrue);
    });

    test('a host that fails is reported with its exit code', () async {
      final source = await openSource(['--run', 'false'], demo: _noDemo);
      expect(source.problem, isNull);
      expect(await source.hostExit, isNot(0));
    }, skip: Platform.isWindows ? 'needs a POSIX false' : null);
  });

  testWidgets('a source problem is shown in the window', (tester) async {
    await tester.pumpWidget(
      RaceViewerApp(
        recording: PresentationRecording.fromLines(const []),
        sourceName: 'x',
        sourceProblem: 'Файл не открывается: x',
        glyphs: glyphs,
      ),
    );
    expect(find.text('Файл не открывается: x'), findsOneWidget);
  });

  testWidgets('a host that exits without snapshots is named', (tester) async {
    await tester.pumpWidget(
      RaceViewerApp(
        recording: PresentationRecording.fromLines(const []),
        sourceName: 'host',
        hostExit: Future.value(3),
        glyphs: glyphs,
      ),
    );
    await tester.pump();
    expect(find.textContaining('кодом 3'), findsOneWidget);
  });

  testWidgets('the exit code of a host stays with its own stream', (
    tester,
  ) async {
    final exit = Completer<int>();
    final demo = loadDemo();
    await tester.pumpWidget(
      RaceViewerApp(
        recording: PresentationRecording.fromLines(const []),
        sourceName: 'host',
        hostExit: exit.future,
        glyphs: glyphs,
        openStream: () async =>
            ('demo.jsonl', File(goldenStream).readAsBytesSync()),
      ),
    );
    await tester.tap(find.byTooltip('Открыть поток (.jsonl)'));
    await tester.pumpAndSettle();
    exit.complete(3);
    await tester.pump();
    expect(find.textContaining('код 3'), findsNothing);
    expect(demo.snapshots, isNotEmpty);
  });
}
