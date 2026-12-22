import 'dart:async';
import 'dart:convert';
import 'dart:io';

import 'package:flutter/widgets.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:race_presentation_protocol/race_presentation_protocol.dart';
import 'package:race_viewer/app.dart';
import 'package:race_viewer/painter/prepared_frame_painter.dart';

import 'test_support.dart';

void main() {
  final demo = loadDemo();
  final glyphs = loadArenaFromDesign();

  String clock(WidgetTester tester) =>
      tester.widget<Text>(find.byKey(const Key('clock'))).data!;

  testWidgets('play advances race time, step jumps to the next snapshot', (
    tester,
  ) async {
    await tester.pumpWidget(
      RaceViewerApp(recording: demo, sourceName: 'demo', glyphs: glyphs),
    );
    expect(clock(tester), startsWith('0.0 с · тик 0'));
    // The race picture fills the window; the control bar stays a bar.
    final canvas = tester.getSize(
      find.byWidgetPredicate(
        (w) => w is CustomPaint && w.painter is PreparedFramePainter,
      ),
    );
    expect(canvas.height, greaterThan(400));
    await tester.tap(find.byKey(const Key('step')));
    await tester.pump();
    expect(clock(tester), startsWith('0.5 с · тик 5'));
    await tester.tap(find.byKey(const Key('play')));
    await tester.pump();
    await tester.pump(const Duration(seconds: 1));
    expect(clock(tester), startsWith('1.5 с'));
    await tester.tap(find.byKey(const Key('play')));
    await tester.pump();
  });

  testWidgets('save to disk hands the frames kept to the save callback', (
    tester,
  ) async {
    String? savedName;
    String? savedText;
    await tester.pumpWidget(
      RaceViewerApp(
        recording: demo,
        sourceName: 'demo',
        glyphs: glyphs,
        saveStream: (name, lines) async {
          savedName = name;
          savedText = lines.map((line) => '$line\n').join();
          return '/tmp/$name';
        },
      ),
    );
    await tester.tap(find.byKey(const Key('save')));
    await tester.pumpAndSettle();
    expect(savedName, endsWith('.jsonl'));
    final again = PresentationRecording.fromBytes(utf8.encode(savedText!));
    expect(again.error, isNull);
    expect(again.snapshots.length, demo.snapshots.length);
    expect(find.textContaining('Сохранено'), findsOneWidget);
  });

  testWidgets('a broken stream shows the reader error instead of a picture', (
    tester,
  ) async {
    final broken = PresentationRecording.fromLines(['{"kind":"snapshot"}']);
    await tester.pumpWidget(
      RaceViewerApp(recording: broken, sourceName: 'bad', glyphs: glyphs),
    );
    expect(find.textContaining('missing_begin'), findsOneWidget);
  });

  testWidgets('live stream: waits for frames, shows the live chip, ends', (
    tester,
  ) async {
    final source = StreamController<List<int>>();
    final live = LiveRecording.listen(source.stream);
    final lines = File(goldenStream).readAsLinesSync();
    await tester.pumpWidget(
      RaceViewerApp(recording: live, sourceName: 'live', glyphs: glyphs),
    );
    expect(find.textContaining('Жду первые кадры'), findsOneWidget);
    source.add(utf8.encode('${lines.take(40).join('\n')}\n'));
    await tester.pump();
    await tester.pump(const Duration(milliseconds: 100));
    expect(find.byKey(const Key('live')), findsOneWidget);
    expect(find.byKey(const Key('clock')), findsOneWidget);
    await source.close();
    await tester.pump();
    expect(find.byKey(const Key('live')), findsNothing);
    expect(clock(tester), contains('поток оборван'));
  });

  testWidgets('debug scope: the debug panel lists the crews on request', (
    tester,
  ) async {
    final race = loadRace();
    tester.view.physicalSize = const Size(1400, 800);
    tester.view.devicePixelRatio = 1;
    addTearDown(tester.view.reset);
    await tester.pumpWidget(
      RaceViewerApp(recording: race, sourceName: 'race', glyphs: glyphs),
    );
    expect(find.byKey(const Key('debug-panel')), findsNothing);
    await tester.tap(find.byKey(const Key('debug')));
    await tester.pump();
    expect(find.byKey(const Key('debug-panel')), findsOneWidget);
    expect(find.text('crew.1'), findsWidgets);
    expect(find.text('дорожка'), findsOneWidget);
    await tester.tap(find.byKey(const Key('debug')));
    await tester.pump();
    expect(find.byKey(const Key('debug-panel')), findsNothing);
  });

  testWidgets('public scope has no debug button', (tester) async {
    await tester.pumpWidget(
      RaceViewerApp(recording: demo, sourceName: 'demo', glyphs: glyphs),
    );
    expect(find.byKey(const Key('debug')), findsNothing);
  });
}
