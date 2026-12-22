import 'dart:math' as math;

import 'package:race_prepared_frame/race_prepared_frame.dart';
import 'package:race_presentation_protocol/race_presentation_protocol.dart';

/// Position and travel direction on the track.
final class Pose {
  const Pose(this.position, this.heading);

  final Point position;

  /// Radians, measured from +x towards +y (world y grows downwards, as on screen).
  final double heading;
}

/// Schematic, non-authoritative layout of the track (ADR-0005 consequences):
/// sections are laid end to end along a closed loop driven anticlockwise on
/// screen. When every turn gives the radius of lane 0 (the lane model,
/// ADR-0007) and the turns add up to a full turn, each turn bends by its
/// length over that radius, as in the race. Otherwise turn sections share a
/// full turn in proportion to their length, so the loop always closes; all
/// other kinds are straight. A track with no turn section at all is drawn as a
/// circle, every section bending alike. The core owns lane lengths
/// (TrackModel); this layout is only the picture of them.
///
/// The reference line is the centre line of lane 0 (ADR-0007); positive
/// lateral offsets point outwards, away from the infield.
final class SchematicTrackLayout {
  SchematicTrackLayout._(this._segments, this.lapLength, this._closure);

  factory SchematicTrackLayout(TrackDefinition track) {
    final realTurns = track.sections
        .where((s) => s.kind == SectionKind.turn)
        .fold(0.0, (sum, s) => sum + s.lengthMeters);
    final noTurns = realTurns <= 0;
    final turnTotal = noTurns ? track.lapLengthMeters : realTurns;
    // With the lane model every turn gives the radius of lane 0, so its arc
    // turns by length / radius, as in the race. Without it the turns share a
    // full turn by length.
    final turns = track.sections.where((s) => s.kind == SectionKind.turn);
    final givenSweep = turns.fold(
      0.0,
      (sum, s) => sum + s.lengthMeters / (s.innerRadiusMeters ?? double.nan),
    );
    // Real radii only when they close the loop (within a degree); a track
    // whose turns bend by more or less than 360° would not join up.
    final radii =
        !noTurns &&
        turns.every((s) => (s.innerRadiusMeters ?? 0) > 0) &&
        (givenSweep - 2 * math.pi).abs() < math.pi / 180;
    final segments = <_Segment>[];
    var position = const Point(0, 0);
    var heading = 0.0;
    var start = 0.0;
    for (final section in track.sections) {
      final length = section.lengthMeters;
      final _Segment segment;
      if (noTurns || section.kind == SectionKind.turn) {
        // Left turn on screen: heading decreases (y down).
        final sweep = radii && section.kind == SectionKind.turn
            ? -length / section.innerRadiusMeters!
            : -2 * math.pi * length / turnTotal;
        segment = _Arc(
          start,
          length,
          position,
          heading,
          sweep,
          synthetic: noTurns,
        );
      } else {
        segment = _Straight(start, length, position, heading);
      }
      segments.add(segment);
      final end = segment.poseAt(length);
      position = end.position;
      heading = end.heading;
      start += length;
    }
    // A loop closes only when straights match; spread the gap along the lap.
    final closure = position;
    return SchematicTrackLayout._(List.unmodifiable(segments), start, closure);
  }

  final List<_Segment> _segments;

  /// Length of one lap along the reference line.
  final double lapLength;
  final Point _closure;

  /// Pose on the reference line shifted by [lateral] metres outwards.
  /// Progress wraps per lap; the start/finish line is at progress 0.
  Pose poseAt(double progress, [double lateral = 0]) {
    var s = progress % lapLength;
    if (s < 0) s += lapLength;
    final segment = _segments.lastWhere(
      (seg) => seg.start <= s,
      orElse: () => _segments.first,
    );
    final local = segment.poseAt(s - segment.start);
    final fraction = s / lapLength;
    final base = Point(
      local.position.x - _closure.x * fraction,
      local.position.y - _closure.y * fraction,
    );
    // Outward is to the right of travel: rotate heading by +90° (y down).
    final out = Point(-math.sin(local.heading), math.cos(local.heading));
    return Pose(
      Point(base.x + out.x * lateral, base.y + out.y * lateral),
      local.heading,
    );
  }

  /// Points along one lap at [lateral], closed (first point repeated last).
  List<Point> loop(double lateral, {double maxStep = 2.0}) {
    final points = <Point>[];
    for (final segment in _segments) {
      final steps = segment.isStraight
          ? 1
          : math.max(2, (segment.length / maxStep).ceil());
      for (var i = 0; i < steps; i++) {
        points.add(
          poseAt(segment.start + segment.length * i / steps, lateral).position,
        );
      }
    }
    points.add(points.first);
    return points;
  }

  /// Start progress of every section in lap order.
  List<double> get sectionStarts => [for (final s in _segments) s.start];

  /// Centres of the turn arcs in lap order, shifted like the loop itself.
  List<Point> get turnCenters => [
    for (final s in _segments)
      if (s is _Arc && !s.synthetic)
        Point(
          s.center.x - _closure.x * (s.start + s.length / 2) / lapLength,
          s.center.y - _closure.y * (s.start + s.length / 2) / lapLength,
        ),
  ];
}

sealed class _Segment {
  const _Segment(this.start, this.length);

  final double start;
  final double length;

  bool get isStraight;
  Pose poseAt(double offset);
}

final class _Straight extends _Segment {
  const _Straight(super.start, super.length, this.origin, this.heading);

  final Point origin;
  final double heading;

  @override
  bool get isStraight => true;

  @override
  Pose poseAt(double offset) => Pose(
    Point(
      origin.x + math.cos(heading) * offset,
      origin.y + math.sin(heading) * offset,
    ),
    heading,
  );
}

final class _Arc extends _Segment {
  _Arc(
    super.start,
    super.length,
    Point origin,
    this.startHeading,
    this.sweep, {
    this.synthetic = false,
  }) : radius = length / sweep.abs(),
       center = Point(
         // Centre lies to the left of travel for a left turn (y down).
         origin.x + math.sin(startHeading) * (length / sweep.abs()),
         origin.y - math.cos(startHeading) * (length / sweep.abs()),
       );

  final double startHeading;
  final double sweep;

  /// A bend of a track without turn sections, not a real turn.
  final bool synthetic;
  final double radius;
  final Point center;

  @override
  bool get isStraight => false;

  @override
  Pose poseAt(double offset) {
    final heading = startHeading + sweep * offset / length;
    return Pose(
      Point(
        center.x - math.sin(heading) * radius,
        center.y + math.cos(heading) * radius,
      ),
      heading,
    );
  }
}
