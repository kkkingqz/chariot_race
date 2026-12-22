import 'dart:convert';
import 'dart:io';
import 'dart:math' as math;

import 'package:race_prepared_frame/race_prepared_frame.dart';
import 'package:race_presentation_protocol/race_presentation_protocol.dart';
import 'package:race_vector_prepare/race_vector_prepare.dart';
import 'package:test/test.dart';

/// The same golden stream the C++ test writes (fixtures/presentation).
final demo = PresentationRecording.fromLines(
  const LineSplitter().convert(
    File('../../../fixtures/presentation/scripted_demo.jsonl')
        .readAsStringSync(),
  ),
);

/// The Arena symbol set (viewer/design/symbols).
final arena = GlyphCatalog.fromSvg({
  for (final folder in GlyphIds.folders)
    for (final file in Directory(
      '../../design/symbols/$folder',
    ).listSync().whereType<File>())
      if (file.path.endsWith('.svg'))
        GlyphIds.forAsset(folder, file.uri.pathSegments.last): file
            .readAsStringSync(),
});

/// wspinger design/symbols/devices/router.svg: single-colour symbol format.
const routerSvg =
    '<svg xmlns="http://www.w3.org/2000/svg" width="48" height="48" viewBox="0 0 48 48">'
    '<path d="M27 21L35 13M30 13H35V18M21 27L13 35M13 30V35H18M13 13L21 21M16 21H21V16M35 35L27 27M32 27H27V32" '
    'fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"/></svg>';

TrackDefinition track(List<(SectionKind, double)> sections) => TrackDefinition(
  trackId: 't',
  laps: 1,
  sections: [
    for (var i = 0; i < sections.length; i++)
      TrackSection(
        sectionId: 's$i',
        kind: sections[i].$1,
        lengthMeters: sections[i].$2,
        laneCount: 2,
      ),
  ],
);

double distance(Point a, Point b) =>
    math.sqrt(math.pow(a.x - b.x, 2) + math.pow(a.y - b.y, 2));

Iterable<Point> pointsOf(PreparedOp op) sync* {
  switch (op) {
    case PreparedPath(:final commands):
      for (final c in commands) {
        switch (c) {
          case MoveTo(:final to) || LineTo(:final to):
            yield to;
          case CubicTo(:final control1, :final control2, :final to):
            yield control1;
            yield control2;
            yield to;
          case ClosePath():
            break;
        }
      }
    case PreparedCircle(:final center):
      yield center;
    case PreparedGlyph(:final center):
      yield center;
    case PreparedText(:final position):
      yield position;
  }
}

Iterable<Argb> coloursOf(PreparedOp op) sync* {
  switch (op) {
    case PreparedPath(:final fill, :final stroke) ||
        PreparedCircle(:final fill, :final stroke):
      if (fill != null) yield fill;
      if (stroke != null) yield stroke.color;
    case PreparedGlyph(:final shapes):
      for (final shape in shapes) {
        if (shape.fill case final fill?) yield fill;
        if (shape.stroke case final stroke?) yield stroke.color;
      }
    case PreparedText(:final color, :final plate):
      yield color;
      if (plate != null) yield plate;
  }
}

void main() {
  group('schematic track layout', () {
    final layout = SchematicTrackLayout(demo.begin!.track);

    test('demo loop has the lap length and closes', () {
      expect(layout.lapLength, 320);
      expect(
        distance(layout.poseAt(0).position, layout.poseAt(320).position),
        lessThan(1e-9),
      );
      expect(layout.sectionStarts, [0, 100, 160, 260]);
    });

    test('turns are half circles of radius length / pi', () {
      expect(
        distance(layout.poseAt(100).position, layout.poseAt(160).position),
        closeTo(2 * 60 / math.pi, 1e-9),
      );
      expect(layout.poseAt(160).heading, closeTo(-math.pi, 1e-9));
      final centers = layout.turnCenters;
      expect(centers, hasLength(2));
      expect(
        distance(centers[0], layout.poseAt(130).position),
        closeTo(60 / math.pi, 1e-9),
      );
    });

    test('a track without turns is drawn as a closed circle', () {
      final straight = SchematicTrackLayout(
        track([(SectionKind.straight, 100), (SectionKind.rough, 60)]),
      );
      expect(
        distance(straight.poseAt(0).position, straight.poseAt(160).position),
        lessThan(1e-9),
      );
      // Half a lap away is a diameter of the circle, not the same point.
      expect(
        distance(straight.poseAt(0).position, straight.poseAt(80).position),
        closeTo(2 * 160 / (2 * math.pi), 1e-9),
      );
      expect(straight.turnCenters, isEmpty);
      final loop = straight.loop(0);
      expect(distance(loop.first, loop.last), lessThan(1e-9));
      expect(loop.length, greaterThan(10));
    });

    test(
      'travel is anticlockwise on screen: first turn goes up (y decreases)',
      () {
        expect(
          layout.poseAt(130).position.y,
          lessThan(layout.poseAt(100).position.y),
        );
      },
    );

    test('positive lateral points away from the infield', () {
      final loop = layout.loop(0);
      final centre = Point(
        loop.map((p) => p.x).reduce((a, b) => a + b) / loop.length,
        loop.map((p) => p.y).reduce((a, b) => a + b) / loop.length,
      );
      for (final progress in [10.0, 130.0, 210.0, 290.0]) {
        expect(
          distance(layout.poseAt(progress, 3).position, centre),
          greaterThan(distance(layout.poseAt(progress, 0).position, centre)),
          reason: 'progress $progress',
        );
      }
    });

    test('unequal straights still give a continuous loop', () {
      final uneven = SchematicTrackLayout(
        track([
          (SectionKind.straight, 100),
          (SectionKind.turn, 60),
          (SectionKind.straight, 80),
          (SectionKind.turn, 60),
        ]),
      );
      expect(
        distance(
          uneven.poseAt(0).position,
          uneven.poseAt(uneven.lapLength - 1e-9).position,
        ),
        lessThan(1e-6),
      );
    });

    test('progress past a lap wraps to the same place', () {
      expect(
        distance(layout.poseAt(30).position, layout.poseAt(350).position),
        lessThan(1e-9),
      );
    });
  });

  group('glyph catalog', () {
    test('reads the single-colour wspinger format', () {
      final glyph = parseSvgGlyph(routerSvg);
      expect(glyph.unitsPerGlyph, 48);
      expect(glyph.shapes.single.role, isNull);
      expect(glyph.shapes.single.strokeWidth, 2);
    });

    test('reads the whole Arena set with roles', () {
      expect(arena.ids, hasLength(32));
      expect(
        arena['chariot-biga']!.shapes.map((s) => s.role),
        containsAll(['body', 'edge', 'horse', 'wheel']),
      );
      expect(arena['badge-injury']!.unitsPerGlyph, 16);
      expect(arena['effect-contact'], isNotNull);
    });

    test('asset file names map to the IDs Prepare asks for', () {
      expect(
        GlyphIds.forAsset('crew', 'chariot-quadriga.svg'),
        GlyphIds.chariotFor(4),
      );
      expect(GlyphIds.forAsset('badges', 'dnf.svg'), GlyphIds.badge('dnf'));
      expect(
        GlyphIds.forAsset('effects', 'finish_crossed.svg'),
        GlyphIds.effect('finish_crossed'),
      );
      expect(GlyphIds.chariotFor(3), 'chariot-biga');
    });
  });

  group('theme', () {
    test('every role used by the Arena set resolves in both themes', () {
      for (final theme in [RaceTheme.arenaLight, RaceTheme.arenaDark]) {
        for (final id in arena.ids) {
          for (final shape in arena[id]!.shapes) {
            for (final faction in arenaFactions) {
              expect(
                () => theme.role(shape.role, crewPrefix: 'crew.$faction'),
                returnsNormally,
                reason: '$id ${shape.role}',
              );
            }
            expect(() => theme.role(shape.role), returnsNormally);
          }
        }
      }
    });

    test('roles map to the documented tokens', () {
      const theme = RaceTheme.arenaLight;
      expect(theme.role('body', crewPrefix: 'crew.red'), Argb(0xFFD93025));
      expect(theme.role('fxWarning'), theme['fx.warning']);
      expect(theme.role('badgeGlyph'), theme['badge.glyph']);
      expect(theme.role('horse'), theme['glyph.horse']);
      expect(() => theme['no.such.token'], throwsArgumentError);
    });
  });

  group('prepare', () {
    final begin = demo.begin!;

    test(
      'every demo snapshot prepares into finite geometry inside the bounds',
      () {
        for (final theme in [RaceTheme.arenaLight, RaceTheme.arenaDark]) {
          final preparer = RacePreparer(
            begin,
            VectorContent(theme: theme, glyphs: arena),
          );
          for (final snapshot in demo.snapshots) {
            final frame = preparer.prepare(snapshot, effects: demo.effects);
            expect(frame.revision, snapshot.revision);
            for (final op in frame.ops) {
              for (final p in pointsOf(op)) {
                expect(p.x.isFinite && p.y.isFinite, isTrue);
                expect(
                  p.x,
                  inInclusiveRange(frame.bounds.left, frame.bounds.right),
                );
                expect(
                  p.y,
                  inInclusiveRange(frame.bounds.top, frame.bounds.bottom),
                );
              }
            }
          }
        }
      },
    );

    test(
      'crews are biga glyphs in faction colours, rotated to the heading',
      () {
        final preparer = RacePreparer(begin, VectorContent(glyphs: arena));
        final snapshot = demo.snapshots[20];
        final frame = preparer.prepare(snapshot);
        final crews = frame.ops
            .whereType<PreparedGlyph>()
            .where(
              (g) => g.shapes.length == arena['chariot-biga']!.shapes.length,
            )
            .toList();
        expect(crews, hasLength(2));
        final colours = crews
            .map(
              (g) => g.shapes.expand((s) => [s.fill, s.stroke?.color]).toSet(),
            )
            .toList();
        expect(colours[0], contains(RaceTheme.arenaLight['crew.red.body']));
        expect(colours[1], contains(RaceTheme.arenaLight['crew.blue.body']));
        final pose = preparer.layout.poseAt(
          snapshot.crews[0].progressMeters,
          snapshot.crews[0].lateralMeters,
        );
        expect(crews[0].rotation, pose.heading);
      },
    );

    test('without glyphs crews fall back to faction circles', () {
      final frame = RacePreparer(
        begin,
        const VectorContent(),
      ).prepare(demo.snapshots[20]);
      expect(frame.ops.whereType<PreparedCircle>().map((c) => c.fill), [
        RaceTheme.arenaLight['crew.red.body'],
        RaceTheme.arenaLight['crew.blue.body'],
      ]);
    });

    test(
      'static layers: spina with two metae and a lap counter, chequered line',
      () {
        final frame = RacePreparer(
          begin,
          VectorContent(glyphs: arena),
        ).prepare(demo.snapshots.first);
        final glyphs = frame.ops.whereType<PreparedGlyph>().toList();
        final metae = glyphs
            .where((g) => g.shapes.length == arena['meta']!.shapes.length)
            .length;
        expect(metae, greaterThanOrEqualTo(2));
        final chequers = frame.ops.whereType<PreparedPath>().where(
          (p) =>
              p.fill == RaceTheme.arenaLight['glyph.startDark'] ||
              p.fill == RaceTheme.arenaLight['glyph.startLight'],
        );
        expect(chequers.length, 2 * (2 * 16 / 4).ceil());
      },
    );

    test('pass effect shows only within its window', () {
      final pass = demo.effects.firstWhere(
        (e) => e.effectId == 'pass_completed',
      );
      final preparer = RacePreparer(begin, VectorContent(glyphs: arena));
      final fxCount = arena['effect-pass_completed']!.shapes.length;
      int shown(PresentationSnapshot s) => preparer
          .prepare(s, effects: [pass])
          .ops
          .whereType<PreparedGlyph>()
          .where(
            (g) =>
                g.size == 36 * const VectorContent().sceneUnit &&
                g.rotation == 0 &&
                g.shapes.length == fxCount,
          )
          .length;
      expect(shown(demo.snapshots.firstWhere((s) => s.tick == pass.tick)), 2);
      expect(
        shown(demo.snapshots.firstWhere((s) => s.tick > pass.tick + 10)),
        0,
      );
    });

    test('finished crews get a place label and a finished badge', () {
      final frame = RacePreparer(
        begin,
        VectorContent(glyphs: arena),
      ).prepare(demo.snapshots.last);
      expect(frame.ops.whereType<PreparedText>().map((t) => t.text), [
        '2 · crew.1',
        '1 · crew.2',
      ]);
      expect(
        frame.ops.whereType<PreparedCircle>().where(
          (c) => c.fill == RaceTheme.arenaLight['badge.finished'],
        ),
        hasLength(2),
      );
    });

    test('a crew out of the race is wrecked and grey with its badges', () {
      final snapshot = demo.snapshots[5];
      final hurt = PresentationSnapshot(
        revision: snapshot.revision,
        tick: snapshot.tick,
        status: snapshot.status,
        crews: [
          CrewPresentation(
            crewId: snapshot.crews[0].crewId,
            lap: 1,
            sectionId: snapshot.crews[0].sectionId,
            progressMeters: snapshot.crews[0].progressMeters,
            lateralMeters: snapshot.crews[0].lateralMeters,
            speedMps: 0,
            state: CrewState.incapacitated,
            badges: const ['injury'],
          ),
          snapshot.crews[1],
        ],
      );
      final frame = RacePreparer(
        begin,
        VectorContent(glyphs: arena),
      ).prepare(hurt);
      final wrecked = frame.ops.whereType<PreparedGlyph>().where(
        (g) => g.shapes.length == arena['chariot-wrecked']!.shapes.length,
      );
      expect(wrecked, hasLength(1));
      expect(
        wrecked.single.shapes.map((s) => s.fill),
        contains(RaceTheme.arenaLight['crew.out.body']),
      );
      final injuryCircles = frame.ops.whereType<PreparedCircle>().where(
        (c) =>
            c.fill == RaceTheme.arenaLight['badge.injury'] &&
            c.radius == 6 * const VectorContent().sceneUnit,
      );
      expect(
        injuryCircles,
        hasLength(2),
        reason: 'injury badge and incapacitated state badge',
      );
    });

    test('dark theme changes colours, not geometry', () {
      final light = RacePreparer(
        begin,
        VectorContent(glyphs: arena),
      ).prepare(demo.snapshots[40]);
      final dark = RacePreparer(
        begin,
        VectorContent(glyphs: arena, theme: RaceTheme.arenaDark),
      ).prepare(demo.snapshots[40]);
      expect(
        light.ops.expand(pointsOf).toList(),
        dark.ops.expand(pointsOf).toList(),
      );
      expect(
        light.ops.expand(coloursOf).toList(),
        isNot(dark.ops.expand(coloursOf).toList()),
      );
    });

    test('prepare is deterministic', () {
      final a = RacePreparer(
        begin,
        VectorContent(glyphs: arena),
      ).prepare(demo.snapshots[40]);
      final b = RacePreparer(
        begin,
        VectorContent(glyphs: arena),
      ).prepare(demo.snapshots[40]);
      expect(a.ops.expand(pointsOf).toList(), b.ops.expand(pointsOf).toList());
    });
  });

  test('interpolation moves only geometry', () {
    final a = demo.snapshots[10];
    final b = demo.snapshots[11];
    final mid = interpolateSnapshots(a, b, 0.5);
    expect(mid.revision, a.revision);
    expect(
      mid.crews[0].progressMeters,
      closeTo(
        (a.crews[0].progressMeters + b.crews[0].progressMeters) / 2,
        1e-9,
      ),
    );
    expect(
      interpolateSnapshots(a, b, 2).crews[0].progressMeters,
      b.crews[0].progressMeters,
    );
  });
}
