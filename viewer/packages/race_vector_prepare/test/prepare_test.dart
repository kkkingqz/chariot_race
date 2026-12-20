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

/// wspinger design/symbols/devices/router.svg: the symbol format Prepare reads.
const routerSvg =
    '<svg xmlns="http://www.w3.org/2000/svg" width="48" height="48" viewBox="0 0 48 48">'
    '<path d="M27 21L35 13M30 13H35V18M21 27L13 35M13 30V35H18M13 13L21 21M16 21H21V16M35 35L27 27M32 27H27V32" '
    'fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"/></svg>';

const filledSvg =
    '<svg viewBox="0 0 16 16"><path d="M2 2H14V14H2Z" fill="currentColor"/></svg>';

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
      final turnStart = layout.poseAt(100).position;
      final turnEnd = layout.poseAt(160).position;
      expect(distance(turnStart, turnEnd), closeTo(2 * 60 / math.pi, 1e-9));
      expect(layout.poseAt(160).heading, closeTo(-math.pi, 1e-9));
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
      final cx = loop.map((p) => p.x).reduce((a, b) => a + b) / loop.length;
      final cy = loop.map((p) => p.y).reduce((a, b) => a + b) / loop.length;
      final centre = Point(cx, cy);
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

    test('a track without turns is a straight line', () {
      final line = SchematicTrackLayout(
        track([(SectionKind.straight, 50), (SectionKind.rough, 30)]),
      );
      expect(line.poseAt(80 - 1e-9).position.x, closeTo(80, 1e-6));
      expect(line.poseAt(40).position.y, 0);
    });

    test('progress past a lap wraps to the same place', () {
      expect(
        distance(layout.poseAt(30).position, layout.poseAt(350).position),
        lessThan(1e-9),
      );
    });
  });

  group('glyph catalog', () {
    test('reads the wspinger symbol format', () {
      final shapes = parseSvgGlyph(routerSvg);
      expect(shapes, hasLength(1));
      expect(shapes.single.fill, isFalse);
      expect(shapes.single.strokeWidth, 2);
      expect(shapes.single.commands.first, isA<MoveTo>());
    });

    test('filled shape', () {
      final shape = parseSvgGlyph(filledSvg).single;
      expect(shape.fill, isTrue);
      expect(shape.strokeWidth, isNull);
      expect(shape.commands.last, isA<ClosePath>());
    });
  });

  group('prepare', () {
    final begin = demo.begin!;

    test(
      'every demo snapshot prepares into finite geometry inside the bounds',
      () {
        final preparer = RacePreparer(begin, const VectorContent());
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
      },
    );

    test('one plate per crew, glyph only when the catalog has it', () {
      final snapshot = demo.snapshots[20];
      int plates(PreparedFrame f) => f.ops
          .whereType<PreparedCircle>()
          .where((c) => c.radius == const VectorContent().crewRadiusMeters)
          .length;
      final plain = RacePreparer(
        begin,
        const VectorContent(),
      ).prepare(snapshot);
      expect(plates(plain), 2);
      expect(plain.ops.whereType<PreparedGlyph>(), isEmpty);

      final withGlyphs = RacePreparer(
        begin,
        VectorContent(glyphs: GlyphCatalog.fromSvg({'chariot-2': routerSvg})),
      ).prepare(snapshot);
      final glyphs = withGlyphs.ops.whereType<PreparedGlyph>().toList();
      expect(glyphs, hasLength(2));
      expect(glyphs.first.color, RaceTheme.schematicLight.crewGlyph);
    });

    test('pass effect is highlighted only within its window', () {
      final pass = demo.effects.firstWhere(
        (e) => e.effectId == 'pass_completed',
      );
      final preparer = RacePreparer(begin, const VectorContent());
      bool highlighted(PresentationSnapshot s) => preparer
          .prepare(s, effects: [pass])
          .ops
          .whereType<PreparedCircle>()
          .any((c) => c.stroke?.color == RaceTheme.schematicLight.accent);
      final at = demo.snapshots.firstWhere((s) => s.tick == pass.tick);
      final late = demo.snapshots.firstWhere((s) => s.tick > pass.tick + 10);
      expect(highlighted(at), isTrue);
      expect(highlighted(late), isFalse);
    });

    test('finished crews show their place in the label', () {
      final frame = RacePreparer(
        begin,
        const VectorContent(),
      ).prepare(demo.snapshots.last);
      final texts = frame.ops
          .whereType<PreparedText>()
          .map((t) => t.text)
          .toList();
      expect(texts, ['2 · crew.1', '1 · crew.2']);
    });

    test('badges get a plate and their glyph', () {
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
        VectorContent(
          glyphs: GlyphCatalog.fromSvg({'badge-injury': filledSvg}),
        ),
      ).prepare(hurt);
      expect(
        frame.ops.whereType<PreparedCircle>().where(
          (c) => c.fill == RaceTheme.schematicLight.badge,
        ),
        hasLength(1),
      );
      expect(frame.ops.whereType<PreparedGlyph>().single.unitsPerGlyph, 16);
      expect(
        frame.ops.whereType<PreparedCircle>().where(
          (c) => c.fill == RaceTheme.schematicLight.out,
        ),
        hasLength(1),
      );
    });

    test('prepare is deterministic', () {
      final a = RacePreparer(
        begin,
        const VectorContent(),
      ).prepare(demo.snapshots[40]);
      final b = RacePreparer(
        begin,
        const VectorContent(),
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
