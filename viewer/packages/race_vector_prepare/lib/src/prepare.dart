import 'dart:math' as math;

import 'package:race_prepared_frame/race_prepared_frame.dart';
import 'package:race_presentation_protocol/race_presentation_protocol.dart';

import 'content.dart';
import 'glyph_catalog.dart';
import 'track_layout.dart';

/// Prepare step (ADR-0005 p.5): resolves a snapshot against the race's
/// immutable [VectorContent] into a self-contained [PreparedFrame].
///
/// Layers, bottom first: canvas, infield, track band, lane lines, section
/// ticks, start/finish line, crews (plate, ring, glyph, badges), effect
/// highlights, labels. The static track layer is built once per race.
///
/// Crew glyphs are drawn facing +x (right) in glyph units and rotated to the
/// travel direction.
final class RacePreparer {
  RacePreparer(this.begin, this.content)
    : layout = SchematicTrackLayout(begin.track) {
    final maxLanes = begin.track.sections.fold(
      1,
      (m, s) => math.max(m, s.laneCount),
    );
    _bandWidth = maxLanes * content.laneWidthMeters;
    _crewIndex = {
      for (var i = 0; i < begin.crews.length; i++) begin.crews[i].crewId: i,
    };
    _staticOps = List.unmodifiable(_buildStatic(maxLanes));
  }

  final PresentationBegin begin;
  final VectorContent content;
  final SchematicTrackLayout layout;
  late final double _bandWidth;
  late final Map<String, int> _crewIndex;
  late final List<PreparedOp> _staticOps;
  late final Bounds _bounds;

  RaceTheme get _theme => content.theme;

  /// [effects] are recent effects; those within the content's effect window
  /// before the snapshot tick are highlighted. Older ones are ignored.
  PreparedFrame prepare(
    PresentationSnapshot snapshot, {
    Iterable<PresentationEffect> effects = const [],
  }) {
    final ops = <PreparedOp>[..._staticOps];
    final labels = <PreparedOp>[];
    final poses = <String, Pose>{};
    for (var i = 0; i < snapshot.crews.length; i++) {
      final crew = snapshot.crews[i];
      final index = _crewIndex[crew.crewId] ?? i;
      final pose = layout.poseAt(crew.progressMeters, crew.lateralMeters);
      poses[crew.crewId] = pose;
      _addCrew(ops, labels, crew, index, pose);
    }
    for (final effect in effects) {
      final age = snapshot.tick - effect.tick;
      if (age < 0 || age > content.effectWindowTicks) continue;
      for (final subject in effect.subjects) {
        final pose = poses[subject];
        if (pose == null) continue;
        ops.add(
          PreparedCircle(
            pose.position,
            content.crewRadiusMeters * 1.6,
            stroke: Stroke(
              effect.effectId == 'finish_crossed'
                  ? _theme.finished
                  : _theme.accent,
              2,
              screenWidth: true,
            ),
          ),
        );
      }
    }
    ops.addAll(labels);
    return PreparedFrame(
      background: _theme.canvas,
      bounds: _bounds,
      ops: List.unmodifiable(ops),
      revision: snapshot.revision,
      tick: snapshot.tick,
    );
  }

  List<PreparedOp> _buildStatic(int maxLanes) {
    final ops = <PreparedOp>[];
    final inner = layout.loop(0);
    final outer = layout.loop(_bandWidth);
    var left = double.infinity, top = double.infinity;
    var right = -double.infinity, bottom = -double.infinity;
    for (final p in outer.followedBy(inner)) {
      left = math.min(left, p.x);
      top = math.min(top, p.y);
      right = math.max(right, p.x);
      bottom = math.max(bottom, p.y);
    }
    final margin = _bandWidth + content.crewRadiusMeters * 3;
    _bounds = Bounds(
      left - margin,
      top - margin,
      right + margin,
      bottom + margin,
    );

    // Track band: outer loop then inner loop reversed (even-odd ring).
    ops.add(PreparedPath(_polygon(outer), fill: _theme.track));
    ops.add(PreparedPath(_polygon(inner), fill: _theme.infield));
    for (var lane = 1; lane < maxLanes; lane++) {
      ops.add(
        PreparedPath(
          _polyline(layout.loop(lane * content.laneWidthMeters)),
          stroke: Stroke(
            _theme.laneLine,
            1,
            screenWidth: true,
            dash: const [6, 4],
          ),
        ),
      );
    }
    final edge = Stroke(_theme.trackEdge, 1.5, screenWidth: true);
    ops.add(PreparedPath(_polyline(inner), stroke: edge));
    ops.add(PreparedPath(_polyline(outer), stroke: edge));
    for (final start in layout.sectionStarts.skip(1)) {
      ops.add(
        PreparedPath(
          _across(start),
          stroke: Stroke(_theme.sectionTick, 1, screenWidth: true),
        ),
      );
    }
    ops.add(PreparedPath(_across(0), stroke: Stroke(_theme.startFinish, 0.4)));
    return ops;
  }

  void _addCrew(
    List<PreparedOp> ops,
    List<PreparedOp> labels,
    CrewPresentation crew,
    int index,
    Pose pose,
  ) {
    final out =
        crew.state == CrewState.dnf ||
        crew.state == CrewState.withdrawn ||
        crew.state == CrewState.incapacitated;
    final radius = content.crewRadiusMeters;
    ops.add(
      PreparedCircle(
        pose.position,
        radius,
        fill: out ? _theme.out : _theme.crewColor(index),
        stroke: Stroke(
          crew.state == CrewState.finished ? _theme.finished : _theme.crewRing,
          crew.state == CrewState.finished ? 2.5 : 1.5,
          screenWidth: true,
          dash: out ? const [3, 3] : null,
        ),
      ),
    );
    final horses = index < begin.crews.length ? begin.crews[index].category : 1;
    final glyph =
        content.glyphs[GlyphIds.chariotFor(horses)] ??
        content.glyphs[GlyphIds.chariot];
    if (glyph != null) {
      ops.add(
        PreparedGlyph(
          glyph,
          center: pose.position,
          rotation: pose.heading,
          size: radius * 1.6,
          color: _theme.crewGlyph,
        ),
      );
    }
    for (var b = 0; b < crew.badges.length; b++) {
      final angle = -math.pi / 4 + b * math.pi / 4;
      final center = Point(
        pose.position.x + math.cos(angle) * radius,
        pose.position.y + math.sin(angle) * radius,
      );
      final badgeRadius = radius * 0.45;
      ops.add(PreparedCircle(center, badgeRadius, fill: _theme.badge));
      final badgeGlyph = content.glyphs[GlyphIds.badge(crew.badges[b])];
      if (badgeGlyph != null) {
        ops.add(
          PreparedGlyph(
            badgeGlyph,
            center: center,
            rotation: 0,
            size: badgeRadius * 1.6,
            color: _theme.badgeGlyph,
            unitsPerGlyph: 16,
          ),
        );
      }
    }
    final labelAt = layout.poseAt(
      crew.progressMeters,
      crew.lateralMeters + radius + content.labelSizeMeters,
    );
    final place = crew.place;
    labels.add(
      PreparedText(
        place == null ? crew.crewId : '$place · ${crew.crewId}',
        position: labelAt.position,
        size: content.labelSizeMeters,
        color: place == null ? _theme.secondaryLabel : _theme.label,
        bold: place != null,
      ),
    );
  }

  /// Segment across the whole band at [progress].
  List<PathCommand> _across(double progress) => [
    MoveTo(layout.poseAt(progress, 0).position),
    LineTo(layout.poseAt(progress, _bandWidth).position),
  ];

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
