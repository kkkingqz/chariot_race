import 'package:flutter/widgets.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:race_vector_prepare/race_vector_prepare.dart';
import 'package:race_viewer/painter/prepared_frame_painter.dart';
import 'package:race_viewer/painter/view_camera.dart';

import 'test_support.dart';

void main() {
  final demo = loadDemo();
  final glyphs = loadArenaFromDesign();
  const size = Size(960, 540);

  setUpAll(loadInter);

  // Start grid, the pass, crew.2 moving inward, the finish.
  final cases = {
    'start': 0,
    'pass': demo.effects.firstWhere((e) => e.effectId == 'pass_completed').tick,
    'inward': 400,
    'finish': demo.snapshots.last.tick,
  };

  for (final (themeName, theme) in [
    ('light', RaceTheme.arenaLight),
    ('dark', RaceTheme.arenaDark),
  ]) {
    for (final entry in cases.entries) {
      testWidgets('arena $themeName ${entry.key}', (tester) async {
        final preparer = RacePreparer(
          demo.begin!,
          VectorContent(theme: theme, glyphs: glyphs),
        );
        final snapshot = demo.snapshots.lastWhere((s) => s.tick <= entry.value);
        final frame = preparer.prepare(
          snapshot,
          effects: demo.effects.where((e) => e.tick <= snapshot.tick),
        );
        tester.view.physicalSize = size;
        tester.view.devicePixelRatio = 1;
        addTearDown(tester.view.reset);
        await tester.pumpWidget(
          Center(
            child: RepaintBoundary(
              child: CustomPaint(
                size: size,
                painter: PreparedFramePainter(
                  frame,
                  ViewCamera.fit(frame.bounds, size),
                ),
              ),
            ),
          ),
        );
        await expectLater(
          find.byType(RepaintBoundary).first,
          matchesGoldenFile('goldens/arena_${themeName}_${entry.key}.png'),
        );
      });
    }
  }

  testWidgets('zoomed in on a crew: text and glyph details', (tester) async {
    final preparer = RacePreparer(demo.begin!, VectorContent(glyphs: glyphs));
    final snapshot = demo.snapshots.firstWhere((s) => s.tick >= cases['pass']!);
    final frame = preparer.prepare(snapshot, effects: demo.effects);
    final crew = preparer.layout
        .poseAt(
          snapshot.crews[1].progressMeters,
          snapshot.crews[1].lateralMeters,
        )
        .position;
    tester.view.physicalSize = size;
    tester.view.devicePixelRatio = 1;
    addTearDown(tester.view.reset);
    const zoom = 60.0;
    final camera = ViewCamera(
      origin: Offset(crew.x, crew.y) - size.center(Offset.zero) / zoom,
      zoom: zoom,
    );
    await tester.pumpWidget(
      Center(
        child: RepaintBoundary(
          child: CustomPaint(
            size: size,
            painter: PreparedFramePainter(frame, camera),
          ),
        ),
      ),
    );
    await expectLater(
      find.byType(RepaintBoundary).first,
      matchesGoldenFile('goldens/arena_light_zoom_pass.png'),
    );
  });
}
