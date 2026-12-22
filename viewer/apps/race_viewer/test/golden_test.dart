import 'package:flutter/widgets.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:race_prepared_frame/race_prepared_frame.dart';
import 'package:race_presentation_protocol/race_presentation_protocol.dart';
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

  group('real race (race-cli present, stage V6)', () {
    final race = loadRace();

    Future<void> paint(
      WidgetTester tester,
      String name,
      PreparedFrame frame,
      ViewCamera camera,
    ) async {
      tester.view.physicalSize = size;
      tester.view.devicePixelRatio = 1;
      addTearDown(tester.view.reset);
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
        matchesGoldenFile('goldens/$name.png'),
      );
    }

    testWidgets('start grid behind the line', (tester) async {
      final frame = RacePreparer(
        race.begin!,
        VectorContent(glyphs: glyphs),
      ).prepare(race.snapshots.first);
      await paint(
        tester,
        'race_light_grid',
        frame,
        ViewCamera.fit(frame.bounds, size),
      );
    });

    testWidgets('lane change, zoomed in', (tester) async {
      final preparer = RacePreparer(race.begin!, VectorContent(glyphs: glyphs));
      final snapshot = race.snapshots.firstWhere(
        (s) => s.crews.any((c) => c.targetLane != null),
      );
      final crew = snapshot.crews.firstWhere((c) => c.targetLane != null);
      final frame = preparer.prepare(
        snapshot,
        effects: race.effects.where((e) => e.tick <= snapshot.tick),
      );
      final at = preparer.layout
          .poseAt(crew.progressMeters, crew.lateralMeters)
          .position;
      const zoom = 14.0;
      final camera = ViewCamera(
        origin: Offset(at.x, at.y) - size.center(Offset.zero) / zoom,
        zoom: zoom,
      );
      await paint(tester, 'race_light_lane_change', frame, camera);
    });

    // G1 (ADR-0018): the log across lanes 0 and 1 and the rough ground before it.
    testWidgets('section surfaces, zoomed in', (tester) async {
      final preparer = RacePreparer(race.begin!, VectorContent(glyphs: glyphs));
      final sections = race.begin!.track.sections;
      final log = sections.indexWhere((s) => s.kind == SectionKind.obstacle);
      final frame = preparer.prepare(race.snapshots.first);
      final at = preparer.layout
          .poseAt(
            preparer.layout.sectionStarts[log] + sections[log].lengthMeters / 2,
            0.75,
          )
          .position;
      const zoom = 12.0;
      final camera = ViewCamera(
        origin: Offset(at.x, at.y) - size.center(Offset.zero) / zoom,
        zoom: zoom,
      );
      await paint(tester, 'race_light_surfaces', frame, camera);
    });
  });
}
