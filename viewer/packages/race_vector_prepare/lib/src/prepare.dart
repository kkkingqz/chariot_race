import 'dart:math' as math;

import 'package:race_prepared_frame/race_prepared_frame.dart';
import 'package:race_presentation_protocol/race_presentation_protocol.dart';

import 'content.dart';
import 'glyph_catalog.dart';
import 'track_layout.dart';

/// The colour token of a section type on the map and in its legend (H5,
/// ADR-0027).
String sectionColorToken(SectionKind kind) => switch (kind) {
  SectionKind.straight => 'section.straight',
  SectionKind.turn => 'section.turn',
  SectionKind.rough => 'section.rough',
  SectionKind.obstacle => 'section.obstacle',
  SectionKind.narrow => 'section.narrow',
};

/// Prepare step (ADR-0005 p.5): resolves a snapshot against the race's
/// immutable [VectorContent] into a self-contained [PreparedFrame].
///
/// Scene of the Arena style (viewer/design/symbols/SymbolSpec.md, "Порядок
/// слоёв сцены"), bottom first: sand and infield, section marks, lane dashes,
/// wall and kerb, spina with metae and lap counter, start/finish chequers,
/// obstacles, crews, effects, badges, labels. Lengths in the spec are scene
/// units; one lane is 16 units. The static layers are built once per race.
final class RacePreparer {
  RacePreparer(this.begin, this.content)
    : layout = SchematicTrackLayout(begin.track),
      _laneWidth = _laneWidthOf(begin.track, content),
      _u = _laneWidthOf(begin.track, content) / 16 {
    _maxLanes = math.max(1, begin.track.lanes);
    // Lanes are centre lines (ADR-0007): lane i at i x width from the
    // reference line, so the band reaches half a lane past both ends.
    _bandInner = -_laneWidth / 2;
    _bandWidth = _maxLanes * _laneWidth;
    _bandOuter = _bandInner + _bandWidth;
    _crewIndex = {
      for (var i = 0; i < begin.crews.length; i++) begin.crews[i].crewId: i,
    };
    _staticOps = List.unmodifiable(_buildStatic());
  }

  final PresentationBegin begin;
  final VectorContent content;
  final SchematicTrackLayout layout;
  final double _laneWidth;
  final double _u;
  late final int _maxLanes;
  late final double _bandInner;
  late final double _bandWidth;
  late final double _bandOuter;

  /// The race's own lane spacing when the track gives one, else the
  /// content's nominal lane width.
  static double _laneWidthOf(TrackDefinition track, VectorContent content) =>
      track.sections.any((s) => s.laneSpacingMeters != null)
      ? track.laneSpacingMeters
      : content.laneWidthMeters;
  late final Map<String, int> _crewIndex;
  late final List<PreparedOp> _staticOps;

  /// The layers that stay the same for the whole race (track, marks, spina).
  List<PreparedOp> get staticOps => _staticOps;
  late final Bounds _bounds;

  RaceTheme get _theme => content.theme;

  /// Size of a 48-unit symbol in the world (scale 0.75 of the spec).
  double get _symbolSize => 36 * _u;

  /// [effects] are recent effects; those that happened within the content's
  /// effect window before [atTick] are shown. [atTick] is the playback
  /// position, which may lie between snapshots; it defaults to the snapshot's
  /// own tick.
  PreparedFrame prepare(
    PresentationSnapshot snapshot, {
    Iterable<PresentationEffect> effects = const [],
    double? atTick,
  }) {
    final now = atTick ?? snapshot.tick.toDouble();
    final window = content.effectWindowSeconds * 1e6 / begin.tickDurationUs;
    final ops = <PreparedOp>[..._staticOps];
    final poses = <String, Pose>{};
    for (var i = 0; i < snapshot.crews.length; i++) {
      final crew = snapshot.crews[i];
      final pose = layout.poseAt(crew.progressMeters, crew.lateralMeters);
      poses[crew.crewId] = pose;
      _addLaneChange(ops, crew);
      _addCrew(ops, crew, _crewIndex[crew.crewId] ?? i, pose);
    }
    for (final effect in effects) {
      final age = now - effect.tick;
      if (age < 0 || age > window) continue;
      final points = [
        for (final subject in effect.subjects)
          if (poses[subject] case final pose?) pose.position,
      ];
      if (points.isEmpty) continue;
      final glyph = content.glyphs[GlyphIds.effect(effect.effectId)];
      if (glyph == null) {
        // Known effects without a symbol of their own get a ring around each
        // subject; unknown effects are skipped (contract).
        final tone = _ringTones[effect.effectId];
        if (tone != null) {
          for (final point in points) {
            ops.add(
              PreparedCircle(
                point,
                16 * _u,
                stroke: Stroke(_theme[tone], 2 * _u),
              ),
            );
          }
        }
        continue;
      }
      // Contact sits between the crews; others mark each subject.
      final at = effect.effectId == 'contact' && points.length >= 2
          ? [
              Point(
                (points[0].x + points[1].x) / 2,
                (points[0].y + points[1].y) / 2,
              ),
            ]
          : points;
      for (final point in at) {
        ops.add(_glyph(glyph, point, 0, _symbolSize));
      }
    }
    for (var i = 0; i < snapshot.crews.length; i++) {
      final crew = snapshot.crews[i];
      _addBadges(ops, crew, poses[crew.crewId]!);
    }
    for (final crew in snapshot.crews) {
      _addLabel(ops, crew);
    }
    return PreparedFrame(
      background: _theme['arena.canvas'],
      bounds: _bounds,
      ops: List.unmodifiable(ops),
      revision: snapshot.revision,
      tick: snapshot.tick,
    );
  }

  /// The band between offsets [from] and [to] along the track from [start]
  /// to [end] metres, as a closed path.
  List<PathCommand> _bandSlice(
    double start,
    double end,
    double from,
    double to,
  ) {
    final steps = math.max(2, ((end - start) / 2).ceil());
    final edge = [
      for (var k = 0; k <= steps; k++)
        layout.poseAt(start + (end - start) * k / steps, from).position,
    ];
    final wall = [
      for (var k = steps; k >= 0; k--)
        layout.poseAt(start + (end - start) * k / steps, to).position,
    ];
    return [
      ..._polyline([...edge, ...wall]),
      const ClosePath(),
    ];
  }

  List<PreparedOp> _buildStatic() {
    final ops = <PreparedOp>[];
    final inner = layout.loop(_bandInner);
    final outer = layout.loop(_bandOuter);
    var left = double.infinity, top = double.infinity;
    var right = -double.infinity, bottom = -double.infinity;
    for (final p in outer) {
      left = math.min(left, p.x);
      top = math.min(top, p.y);
      right = math.max(right, p.x);
      bottom = math.max(bottom, p.y);
    }
    final margin = _symbolSize * 1.5;
    _bounds = Bounds(
      left - margin,
      top - margin,
      right + margin,
      bottom + margin,
    );

    // 2. Sand band, then infield on top of it.
    ops.add(PreparedPath(_polygon(outer), fill: _theme['arena.sand']));
    ops.add(PreparedPath(_polygon(inner), fill: _theme['arena.infield']));

    // 2b. Each section's own colour over the band (H5, ADR-0027; owner
    // 2026-12-24: own colour per section type plus a legend, no labels on
    // the map). A straight keeps the sand.
    final starts = layout.sectionStarts;
    for (var i = 0; i < begin.track.sections.length; i++) {
      final section = begin.track.sections[i];
      if (section.kind == SectionKind.straight) continue;
      ops.add(
        PreparedPath(
          // A few centimetres past each end, so two coloured sections meet
          // without a sand seam between their antialiased edges.
          _bandSlice(
            starts[i] - 0.05,
            starts[i] + section.lengthMeters + 0.05,
            _bandInner,
            _bandOuter,
          ),
          fill: _theme[sectionColorToken(section.kind)],
        ),
      );
    }

    // 3. Section marks.
    for (var i = 0; i < begin.track.sections.length; i++) {
      final section = begin.track.sections[i];
      final start = starts[i];
      switch (section.kind) {
        case SectionKind.rough:
          // Rougher ground (ADR-0018) gets denser hatching: 6 units apart at
          // roughness 0.5 (and when not given), 3 at 1, 12 near 0.
          final roughness = section.roughness ?? 0.5;
          final step = 6 * _u * 0.5 / math.max(0.25, roughness);
          for (
            var s = start + step / 2;
            s < start + section.lengthMeters;
            s += step
          ) {
            ops.add(
              PreparedPath(
                _across(s),
                stroke: Stroke(_theme['section.rough.hatch'], 1.6 * _u),
              ),
            );
          }
        case SectionKind.narrow:
          for (final s in [start, start + section.lengthMeters - 12 * _u]) {
            for (final (from, to) in [(0.0, 0.25), (1.0, 0.75)]) {
              ops.add(
                PreparedPath([
                  MoveTo(_at(s, from)),
                  LineTo(_at(s + 6 * _u, to)),
                  LineTo(_at(s + 12 * _u, from)),
                  const ClosePath(),
                ], fill: _theme['glyph.stone']),
              );
            }
          }
        case SectionKind.straight || SectionKind.turn || SectionKind.obstacle:
          break;
      }
    }

    // 3b. Lanes a section closes (it opens fewer than the track has): the
    // closed outer lanes are filled along the section.
    for (var i = 0; i < begin.track.sections.length; i++) {
      final section = begin.track.sections[i];
      if (section.laneCount >= _maxLanes) continue;
      final from = _bandInner + section.laneCount * _laneWidth;
      ops.add(
        PreparedPath(
          _bandSlice(
            starts[i],
            starts[i] + section.lengthMeters,
            from,
            _bandOuter,
          ),
          fill: _theme['arena.sand.hatch'],
        ),
      );
    }

    // 4. Lane dashes between lane centre lines.
    for (var lane = 1; lane < _maxLanes; lane++) {
      ops.add(
        PreparedPath(
          _polyline(layout.loop(_bandInner + lane * _laneWidth)),
          stroke: Stroke(
            _theme['arena.sand.line'],
            0.8 * _u,
            dash: [6 * _u, 5 * _u],
          ),
        ),
      );
    }

    // 5. Outer wall and inner kerb.
    ops.add(
      PreparedPath(
        _polyline(outer),
        stroke: Stroke(_theme['arena.wall'], 3 * _u),
      ),
    );
    ops.add(
      PreparedPath(
        _polyline(inner),
        stroke: Stroke(_theme['arena.kerb'], 1.5 * _u),
      ),
    );

    // 6. Spina between the two turn centres, metae at its ends, lap counter.
    final centers = layout.turnCenters;
    if (centers.length == 2) {
      final a = centers[0], b = centers[1];
      final length = math.sqrt(math.pow(b.x - a.x, 2) + math.pow(b.y - a.y, 2));
      if (length > 0) {
        final dir = Point((b.x - a.x) / length, (b.y - a.y) / length);
        final normal = Point(-dir.y, dir.x);
        final half = 6 * _u;
        Point at(Point p, double n) =>
            Point(p.x + normal.x * n, p.y + normal.y * n);
        ops.add(
          PreparedPath(
            [
              MoveTo(at(a, half)),
              LineTo(at(b, half)),
              LineTo(at(b, -half)),
              LineTo(at(a, -half)),
              const ClosePath(),
            ],
            fill: _theme['glyph.stone'],
            stroke: Stroke(_theme['glyph.stoneEdge'], 1.2 * _u),
          ),
        );
        final rotation = math.atan2(dir.y, dir.x);
        if (content.glyphs[GlyphIds.meta] case final meta?) {
          ops.add(_glyph(meta, a, 0, _symbolSize));
          ops.add(_glyph(meta, b, 0, _symbolSize));
        }
        if (content.glyphs[GlyphIds.lapCounter] case final counter?) {
          ops.add(
            _glyph(
              counter,
              Point((a.x + b.x) / 2, (a.y + b.y) / 2),
              rotation,
              _symbolSize,
            ),
          );
        }
      }
    }

    // 7. Start/finish chequers: two columns of 4-unit cells across the band.
    final cell = 4 * _u;
    final rows = (_bandWidth / cell).ceil();
    for (var column = 0; column < 2; column++) {
      for (var row = 0; row < rows; row++) {
        final s0 = (column - 1) * cell;
        final l0 = _bandInner + row * cell;
        final l1 = math.min(_bandOuter, l0 + cell);
        ops.add(
          PreparedPath(
            [
              MoveTo(layout.poseAt(s0, l0).position),
              LineTo(layout.poseAt(s0 + cell, l0).position),
              LineTo(layout.poseAt(s0 + cell, l1).position),
              LineTo(layout.poseAt(s0, l1).position),
              const ClosePath(),
            ],
            fill:
                _theme[(row + column).isEven
                    ? 'glyph.startDark'
                    : 'glyph.startLight'],
          ),
        );
      }
    }

    // 8. Obstacles: each fixed obstacle the race gives (ADR-0018) on every
    // lane it lies on, at its point of the section: a block across the lane
    // with the obstacle symbol; an obstacle section without obstacles keeps
    // one symbol in its middle.
    final obstacleGlyph = content.glyphs[GlyphIds.obstacle];
    for (var i = 0; i < begin.track.sections.length; i++) {
      final section = begin.track.sections[i];
      if (section.kind != SectionKind.obstacle) continue;
      if (section.obstacles.isEmpty) {
        if (obstacleGlyph == null) continue;
        final pose = layout.poseAt(
          starts[i] + section.lengthMeters / 2,
          _bandInner + _bandWidth / 2,
        );
        ops.add(
          _glyph(obstacleGlyph, pose.position, pose.heading, _symbolSize),
        );
        continue;
      }
      for (final fixed in section.obstacles) {
        final s = starts[i] + fixed.atFraction * section.lengthMeters;
        for (final lane in fixed.lanes) {
          final lateral = lane * _laneWidth;
          final half = _laneWidth * 0.45;
          ops.add(
            PreparedPath(
              [
                MoveTo(layout.poseAt(s - 6 * _u, lateral - half).position),
                LineTo(layout.poseAt(s + 6 * _u, lateral - half).position),
                LineTo(layout.poseAt(s + 6 * _u, lateral + half).position),
                LineTo(layout.poseAt(s - 6 * _u, lateral + half).position),
                const ClosePath(),
              ],
              fill: _theme['glyph.obstacle'],
              stroke: Stroke(_theme['glyph.obstacleEdge'], 0.8 * _u),
            ),
          );
          if (obstacleGlyph == null) continue;
          final pose = layout.poseAt(s, lateral);
          ops.add(
            _glyph(
              obstacleGlyph,
              pose.position,
              pose.heading,
              _symbolSize * 0.8,
            ),
          );
        }
      }
    }
    return ops;
  }

  /// Effects of the race model (V6) that the Arena set has no symbol for,
  /// drawn as a ring in this token's colour.
  static const _ringTones = {
    'control_lost': 'fx.danger',
    'crew_wrecked': 'fx.danger',
    'crew_riderless': 'fx.danger',
    'aggression': 'fx.warning',
    'lane_change_failed': 'fx.warning',
    'dodged': 'fx.neutral',
    'control_regained': 'fx.positive',
    'crew_left_track': 'fx.neutral',
    'obstacle_cleared': 'fx.positive',
  };

  static bool _isOut(CrewState state) =>
      state == CrewState.dnf ||
      state == CrewState.withdrawn ||
      state == CrewState.incapacitated;

  void _addCrew(
    List<PreparedOp> ops,
    CrewPresentation crew,
    int index,
    Pose pose,
  ) {
    final out = _isOut(crew.state);
    final prefix = out ? 'crew.out' : 'crew.${_theme.factionFor(index)}';
    final wrecked =
        crew.state == CrewState.dnf || crew.state == CrewState.incapacitated;
    final horses = index < begin.crews.length ? begin.crews[index].category : 2;
    final glyph =
        (wrecked ? content.glyphs[GlyphIds.chariotWrecked] : null) ??
        content.glyphs[GlyphIds.chariotFor(horses)] ??
        content.glyphs[GlyphIds.chariotFor(2)];
    if (glyph == null) {
      ops.add(
        PreparedCircle(
          pose.position,
          10 * _u,
          fill: _theme['$prefix.body'],
          stroke: Stroke(_theme['$prefix.edge'], 1.2 * _u),
        ),
      );
      return;
    }
    ops.add(
      _glyph(
        glyph,
        pose.position,
        pose.heading,
        _symbolSize,
        crewPrefix: prefix,
      ),
    );
  }

  void _addBadges(List<PreparedOp> ops, CrewPresentation crew, Pose pose) {
    final ids = [
      ...crew.badges,
      if (crew.state != CrewState.racing) crew.state.name,
    ];
    for (var i = 0; i < ids.length; i++) {
      final center = Point(
        pose.position.x + (13 + 15 * i) * _u,
        pose.position.y - 13 * _u,
      );
      final token = 'badge.${ids[i]}';
      ops.add(PreparedCircle(center, 7.5 * _u, fill: _theme['badge.halo']));
      ops.add(
        PreparedCircle(
          center,
          6 * _u,
          fill: _theme.has(token) ? _theme[token] : _theme['fx.neutral'],
        ),
      );
      if (content.glyphs[GlyphIds.badge(ids[i])] case final glyph?) {
        ops.add(_glyph(glyph, center, 0, 12 * _u));
      }
    }
  }

  /// A crew changing lanes: a dashed line from it to where it is heading,
  /// a few metres on, in its target lane.
  void _addLaneChange(List<PreparedOp> ops, CrewPresentation crew) {
    final target = crew.targetLane;
    if (target == null || _isOut(crew.state)) return;
    final ahead = math.max(4.0, crew.speedMps * 0.6);
    final from = layout.poseAt(crew.progressMeters, crew.lateralMeters);
    final to = layout.poseAt(crew.progressMeters + ahead, target * _laneWidth);
    ops.add(
      PreparedPath(
        [MoveTo(from.position), LineTo(to.position)],
        stroke: Stroke(
          _theme['arena.label.secondary'],
          1.2 * _u,
          dash: [3 * _u, 3 * _u],
        ),
      ),
    );
    ops.add(
      PreparedCircle(
        to.position,
        2.2 * _u,
        fill: _theme['arena.label.secondary'],
      ),
    );
  }

  void _addLabel(List<PreparedOp> ops, CrewPresentation crew) {
    final at = layout.poseAt(crew.progressMeters, crew.lateralMeters + 26 * _u);
    final place = crew.place;
    ops.add(
      PreparedText(
        place == null ? crew.crewId : '$place · ${crew.crewId}',
        position: at.position,
        size: content.labelSizeMeters,
        color: _theme[place == null ? 'arena.label.secondary' : 'arena.label'],
        plate: _theme['arena.label.plate'],
      ),
    );
  }

  PreparedGlyph _glyph(
    SvgGlyph glyph,
    Point center,
    double rotation,
    double size, {
    String crewPrefix = 'crew.out',
  }) => PreparedGlyph(
    [
      for (final shape in glyph.shapes)
        GlyphShape(
          shape.commands,
          fill: shape.fill
              ? _theme.role(shape.role, crewPrefix: crewPrefix)
              : null,
          stroke: shape.strokeWidth == null
              ? null
              : Stroke(
                  _theme.role(shape.role, crewPrefix: crewPrefix),
                  shape.strokeWidth!,
                ),
        ),
    ],
    center: center,
    rotation: rotation,
    size: size,
    unitsPerGlyph: glyph.unitsPerGlyph,
  );

  /// Segment across the whole band at [progress].
  List<PathCommand> _across(double progress) => [
    MoveTo(layout.poseAt(progress, _bandInner).position),
    LineTo(layout.poseAt(progress, _bandOuter).position),
  ];

  /// A point at [progress], [fraction] of the way across the band (0 = kerb).
  Point _at(double progress, double fraction) =>
      layout.poseAt(progress, _bandInner + _bandWidth * fraction).position;

  static List<PathCommand> _polyline(List<Point> points) => List.unmodifiable([
    MoveTo(points.first),
    for (final p in points.skip(1)) LineTo(p),
  ]);

  static List<PathCommand> _polygon(List<Point> points) =>
      List.unmodifiable([..._polyline(points), const ClosePath()]);
}

/// Visual in-between of two snapshots for smooth playback. Only geometry moves;
/// everything else is taken from [a]. Never feeds back into the race.
PresentationSnapshot interpolateSnapshots(
  PresentationSnapshot a,
  PresentationSnapshot b,
  double t,
) {
  final f = t.clamp(0.0, 1.0);
  return PresentationSnapshot(
    revision: a.revision,
    tick: a.tick,
    status: a.status,
    crews: [
      for (var i = 0; i < a.crews.length; i++)
        if (i < b.crews.length && b.crews[i].crewId == a.crews[i].crewId)
          a.crews[i].copyWith(
            progressMeters:
                a.crews[i].progressMeters +
                (b.crews[i].progressMeters - a.crews[i].progressMeters) * f,
            lateralMeters:
                a.crews[i].lateralMeters +
                (b.crews[i].lateralMeters - a.crews[i].lateralMeters) * f,
          )
        else
          a.crews[i],
    ],
  );
}
