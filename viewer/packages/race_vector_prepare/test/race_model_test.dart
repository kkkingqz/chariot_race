import 'dart:io';
import 'dart:math' as math;

import 'package:race_prepared_frame/race_prepared_frame.dart';
import 'package:race_presentation_protocol/race_presentation_protocol.dart';
import 'package:race_vector_prepare/race_vector_prepare.dart';
import 'package:test/test.dart';

/// A real race written by `race-cli present` (stage V6, debug scope).
final race = PresentationRecording.fromBytes(
  File('../../../fixtures/presentation/oval_race.jsonl').readAsBytesSync(),
);

double distance(Point a, Point b) =>
    math.sqrt(math.pow(a.x - b.x, 2) + math.pow(a.y - b.y, 2));

void main() {
  test('turns follow the race radius of lane 0', () {
    final layout = SchematicTrackLayout(race.begin!.track);
    final sections = race.begin!.track.sections;
    final starts = layout.sectionStarts;
    final turn = sections.indexWhere((s) => s.kind == SectionKind.turn);
    // A 94.25 m turn of radius 30 m is a half circle: its ends are a
    // diameter (60 m) apart, as on the race's oval.
    final a = layout.poseAt(starts[turn]).position;
    final b = layout
        .poseAt(starts[turn] + sections[turn].lengthMeters)
        .position;
    expect(distance(a, b), closeTo(60, 0.05));
    // Lane 3 sits 4.5 m outside lane 0 on the same section.
    final inner = layout.poseAt(starts[turn] + 10).position;
    final outer = layout.poseAt(starts[turn] + 10, 4.5).position;
    expect(distance(inner, outer), closeTo(4.5, 1e-9));
  });

  test('a lane change is drawn towards the target lane', () {
    final snapshot = race.snapshots.firstWhere(
      (s) => s.crews.any((c) => c.targetLane != null),
    );
    final preparer = RacePreparer(race.begin!, const VectorContent());
    final plain = RacePreparer(race.begin!, const VectorContent()).prepare(
      PresentationSnapshot(
        revision: snapshot.revision,
        tick: snapshot.tick,
        status: snapshot.status,
        crews: [
          for (final c in snapshot.crews)
            CrewPresentation(
              crewId: c.crewId,
              lap: c.lap,
              sectionId: c.sectionId,
              progressMeters: c.progressMeters,
              lateralMeters: c.lateralMeters,
              speedMps: c.speedMps,
              state: c.state,
              badges: c.badges,
              place: c.place,
            ),
        ],
      ),
    );
    final frame = preparer.prepare(snapshot);
    final dashed = frame.ops.whereType<PreparedPath>().where(
      (p) => p.stroke?.dash != null && p.commands.length == 2,
    );
    final plainDashed = plain.ops.whereType<PreparedPath>().where(
      (p) => p.stroke?.dash != null && p.commands.length == 2,
    );
    expect(dashed.length, greaterThan(plainDashed.length));
  });

  test('lanes a section closes are filled', () {
    TrackDefinition track(int narrowLanes) => TrackDefinition(
      trackId: 't',
      laps: 1,
      laneCount: 4,
      sections: [
        const TrackSection(
          sectionId: 'a',
          kind: SectionKind.straight,
          lengthMeters: 100,
          laneCount: 4,
        ),
        TrackSection(
          sectionId: 'b',
          kind: SectionKind.narrow,
          lengthMeters: 40,
          laneCount: narrowLanes,
        ),
        const TrackSection(
          sectionId: 'c',
          kind: SectionKind.turn,
          lengthMeters: 94.25,
          laneCount: 4,
          innerRadiusMeters: 30,
          laneSpacingMeters: 1.5,
        ),
      ],
    );
    PresentationBegin begin(int lanes) => PresentationBegin(
      raceId: 'r',
      scope: Scope.public,
      tickDurationUs: 100000,
      track: track(lanes),
      crews: const [
        CrewBegin(
          crewId: 'c1',
          driverId: 'd',
          horseIds: ['h'],
          startLane: 0,
          controlMode: ControlMode.automatic,
        ),
      ],
    );
    int fills(PresentationBegin b) => RacePreparer(
      b,
      const VectorContent(),
    ).staticOps.whereType<PreparedPath>().where((p) => p.fill != null).length;
    expect(fills(begin(2)), fills(begin(4)) + 1);
  });

  test('radii that do not close the loop fall back to shared turns', () {
    TrackDefinition oval(double radius) => TrackDefinition(
      trackId: 't',
      laps: 1,
      laneCount: 4,
      sections: [
        const TrackSection(
          sectionId: 'a',
          kind: SectionKind.straight,
          lengthMeters: 120,
          laneCount: 4,
        ),
        TrackSection(
          sectionId: 'b',
          kind: SectionKind.turn,
          lengthMeters: 94.25,
          laneCount: 4,
          innerRadiusMeters: radius,
          laneSpacingMeters: 1.5,
        ),
        const TrackSection(
          sectionId: 'c',
          kind: SectionKind.straight,
          lengthMeters: 120,
          laneCount: 4,
        ),
        TrackSection(
          sectionId: 'd',
          kind: SectionKind.turn,
          lengthMeters: 94.25,
          laneCount: 4,
          innerRadiusMeters: radius,
          laneSpacingMeters: 1.5,
        ),
      ],
    );
    for (final radius in [25.0, 30.0, 40.0]) {
      final layout = SchematicTrackLayout(oval(radius));
      // The outer lane joins up at the start line: no jump across it.
      final before = layout.poseAt(layout.lapLength - 0.5, 4.5).position;
      final after = layout.poseAt(0.5, 4.5).position;
      expect(distance(before, after), lessThan(1.5), reason: 'radius $radius');
    }
  });

  test('race-model effects without a symbol are drawn as rings', () {
    final snapshot = race.snapshots[20];
    final crew = snapshot.crews.first.crewId;
    final preparer = RacePreparer(race.begin!, const VectorContent());
    PreparedFrame framed(String id) => preparer.prepare(
      snapshot,
      effects: [
        PresentationEffect(
          sequence: 1,
          effectId: id,
          tick: snapshot.tick,
          subjects: [crew],
        ),
      ],
    );
    final base = preparer
        .prepare(snapshot)
        .ops
        .whereType<PreparedCircle>()
        .length;
    expect(
      framed('control_lost').ops.whereType<PreparedCircle>().length,
      base + 1,
    );
    expect(
      framed('no_such_effect').ops.whereType<PreparedCircle>().length,
      base,
    );
  });

  // G1 (ADR-0018): fixed obstacles on their lanes, denser hatching for
  // rougher ground.
  PresentationBegin surfaces({
    double roughness = 0.5,
    List<TrackObstacle> obstacles = const [],
  }) => PresentationBegin(
    raceId: 'r',
    scope: Scope.public,
    tickDurationUs: 100000,
    track: TrackDefinition(
      trackId: 't',
      laps: 1,
      laneCount: 4,
      sections: [
        TrackSection(
          sectionId: 'rough',
          kind: SectionKind.rough,
          lengthMeters: 100,
          laneCount: 4,
          roughness: roughness,
        ),
        TrackSection(
          sectionId: 'log',
          kind: SectionKind.obstacle,
          lengthMeters: 60,
          laneCount: 4,
          obstacles: obstacles,
        ),
        const TrackSection(
          sectionId: 'turn',
          kind: SectionKind.turn,
          lengthMeters: 94.25,
          laneCount: 4,
          innerRadiusMeters: 30,
          laneSpacingMeters: 1.5,
        ),
      ],
    ),
    crews: const [
      CrewBegin(
        crewId: 'c1',
        driverId: 'd',
        horseIds: ['h'],
        startLane: 0,
        controlMode: ControlMode.automatic,
      ),
    ],
  );

  test('a fixed obstacle is drawn on each lane it lies on', () {
    int blocks(PresentationBegin b) {
      final theme = const VectorContent().theme;
      return RacePreparer(b, const VectorContent()).staticOps
          .whereType<PreparedPath>()
          .where((p) => p.fill == theme['glyph.obstacle'])
          .length;
    }

    expect(blocks(surfaces()), 0);
    final two = surfaces(
      obstacles: const [
        TrackObstacle(obstacleId: 'o', atFraction: 0.5, lanes: [0, 1]),
      ],
    );
    expect(blocks(two), 2);
    // The block on lane 1 sits one lane out from the block on lane 0, at
    // half the section.
    final preparer = RacePreparer(two, const VectorContent());
    final start = preparer.layout.sectionStarts[1];
    final lane0 = preparer.layout.poseAt(start + 30, 0).position;
    final lane1 = preparer.layout.poseAt(start + 30, 1.5).position;
    expect(distance(lane0, lane1), closeTo(1.5, 1e-9));
  });

  test('rougher ground is hatched more densely', () {
    int hatches(double roughness) {
      final theme = const VectorContent().theme;
      return RacePreparer(surfaces(roughness: roughness), const VectorContent())
          .staticOps
          .whereType<PreparedPath>()
          .where(
            (p) =>
                p.fill == null &&
                p.stroke?.color == theme['section.rough.hatch'],
          )
          .length;
    }

    expect(hatches(1.0), greaterThan(hatches(0.5)));
    expect(hatches(0.5), greaterThan(hatches(0.25)));
  });

  test('each section type has its own colour; a straight keeps the sand '
      '(H5)', () {
    final content = const VectorContent();
    final theme = content.theme;
    final ops = RacePreparer(
      surfaces(),
      content,
    ).staticOps.whereType<PreparedPath>().toList();
    int filled(String token) => ops.where((p) => p.fill == theme[token]).length;
    for (final kind in SectionKind.values) {
      final token = sectionColorToken(kind);
      expect(theme[token], isNotNull, reason: token);
    }
    // The test track: rough, obstacle, two turns and straights.
    expect(filled('section.rough'), 1);
    expect(filled('section.obstacle'), 1);
    expect(filled('section.turn'), greaterThanOrEqualTo(1));
    // Five different colours in each theme, so the legend tells them apart.
    for (final tokens in [ArenaTokens.light, ArenaTokens.dark]) {
      final colours = {
        for (final kind in SectionKind.values) tokens[sectionColorToken(kind)],
      };
      expect(colours, hasLength(SectionKind.values.length));
    }
  });

  test('section colours stay apart, also for colour-blind eyes (H5)', () {
    // CIE76 ΔE between the colours as seen, and as seen with deuteranopia
    // and protanopia (Machado 2009, severity 1): at least 10 for every pair.
    double lin(int c) {
      final v = c / 255;
      return v <= 0.04045
          ? v / 12.92
          : math.pow((v + 0.055) / 1.055, 2.4) * 1.0;
    }

    double gamma(double c) {
      c = c.clamp(0.0, 1.0);
      return 255 *
          (c <= 0.0031308 ? 12.92 * c : 1.055 * math.pow(c, 1 / 2.4) - 0.055);
    }

    List<double> rgb(int argb) => [
      ((argb >> 16) & 0xFF).toDouble(),
      ((argb >> 8) & 0xFF).toDouble(),
      (argb & 0xFF).toDouble(),
    ];
    List<double> seen(List<double> c, List<List<double>>? m) {
      if (m == null) return c;
      final l = [for (final v in c) lin(v.round())];
      return [
        for (final row in m)
          gamma(row[0] * l[0] + row[1] * l[1] + row[2] * l[2]),
      ];
    }

    List<double> lab(List<double> c) {
      final l = [for (final v in c) lin(v.round())];
      final x = (0.4124 * l[0] + 0.3576 * l[1] + 0.1805 * l[2]) / 0.95047;
      final y = 0.2126 * l[0] + 0.7152 * l[1] + 0.0722 * l[2];
      final z = (0.0193 * l[0] + 0.1192 * l[1] + 0.9505 * l[2]) / 1.08883;
      double f(double t) =>
          t > 0.008856 ? math.pow(t, 1 / 3) * 1.0 : 7.787 * t + 16 / 116;
      return [116 * f(y) - 16, 500 * (f(x) - f(y)), 200 * (f(y) - f(z))];
    }

    const deutan = [
      [0.367322, 0.860646, -0.227968],
      [0.280085, 0.672501, 0.047413],
      [-0.011820, 0.042940, 0.968881],
    ];
    const protan = [
      [0.152286, 1.052583, -0.204868],
      [0.114503, 0.786281, 0.099216],
      [-0.003882, -0.048116, 1.051998],
    ];
    for (final (name, tokens) in [
      ('light', ArenaTokens.light),
      ('dark', ArenaTokens.dark),
    ]) {
      final kinds = SectionKind.values;
      for (var a = 0; a < kinds.length; a++) {
        for (var b = a + 1; b < kinds.length; b++) {
          for (final m in [null, deutan, protan]) {
            final la = lab(seen(rgb(tokens[sectionColorToken(kinds[a])]!), m));
            final lb = lab(seen(rgb(tokens[sectionColorToken(kinds[b])]!), m));
            final de = math.sqrt(
              math.pow(la[0] - lb[0], 2) +
                  math.pow(la[1] - lb[1], 2) +
                  math.pow(la[2] - lb[2], 2),
            );
            expect(
              de,
              greaterThan(10),
              reason: '$name ${kinds[a].name}/${kinds[b].name} $m',
            );
          }
        }
      }
    }
  });

  test('a narrow section is coloured under its closed lanes; a straight is '
      'not coloured (H5)', () {
    final content = const VectorContent();
    final theme = content.theme;
    final begin = surfaces();
    final narrow = PresentationBegin(
      raceId: 'r',
      scope: Scope.public,
      tickDurationUs: 100000,
      track: TrackDefinition(
        trackId: 't',
        laps: 1,
        laneCount: 4,
        sections: [
          const TrackSection(
            sectionId: 'home',
            kind: SectionKind.straight,
            lengthMeters: 80,
            laneCount: 4,
          ),
          const TrackSection(
            sectionId: 'gate',
            kind: SectionKind.narrow,
            lengthMeters: 40,
            laneCount: 2,
          ),
          ...begin.track.sections.skip(2),
        ],
      ),
      crews: begin.crews,
    );
    final ops = RacePreparer(
      narrow,
      content,
    ).staticOps.whereType<PreparedPath>().toList();
    final fill = ops.indexWhere((p) => p.fill == theme['section.narrow']);
    final closed = ops.indexWhere((p) => p.fill == theme['arena.sand.hatch']);
    expect(fill, isNonNegative);
    expect(closed, greaterThan(fill), reason: 'closed lanes on top');
    // Only the band itself is sand: no slice over the straight.
    expect(ops.where((p) => p.fill == theme['arena.sand']), hasLength(1));
  });
}
