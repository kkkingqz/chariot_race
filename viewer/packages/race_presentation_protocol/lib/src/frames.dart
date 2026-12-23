/// Frames of race-presentation/1 (docs/contracts/PRESENTATION.md).
///
/// Immutable value types. Units: metres, metres per second, microseconds,
/// logical ticks. IDs are opaque case-sensitive strings.
library;

const String protocolName = 'race-presentation';
const int protocolSchemaVersion = 1;

/// Largest integer a JSON reader on every platform holds exactly.
const int maxExactInteger = 9007199254740991;

/// public: no hidden values; debug: hidden values for every crew; player
/// (G4, ADR-0021): hidden values only for the crews the player drives.
enum Scope { public, player, debug }

enum SectionKind { straight, turn, rough, obstacle, narrow }

enum ControlMode { automatic, playerDriver, ownerObserved }

enum SessionStatus {
  ready,
  running,
  waitingForInput,
  completed,
  faulted,
  aborted,
}

enum CrewState { racing, finished, dnf, withdrawn, incapacitated }

enum EndReason { completed, faulted, aborted, stopped }

sealed class PresentationFrame {
  const PresentationFrame();
}

/// A fixed obstacle of the track (ADR-0018): it lies across [lanes] at
/// [atFraction] of its section's length (the same share on every lane).
final class TrackObstacle {
  const TrackObstacle({
    required this.obstacleId,
    required this.atFraction,
    required this.lanes,
  });

  final String obstacleId;
  final double atFraction;
  final List<int> lanes;
}

final class TrackSection {
  const TrackSection({
    required this.sectionId,
    required this.kind,
    required this.lengthMeters,
    required this.laneCount,
    this.innerRadiusMeters,
    this.laneSpacingMeters,
    this.roughness,
    this.obstacles = const [],
  });

  final String sectionId;
  final SectionKind kind;

  /// Along lane 0, the innermost lane.
  final double lengthMeters;

  /// Lanes open here, innermost first.
  final int laneCount;

  /// Turn geometry of the lane model (ADR-0007), when the race gives it:
  /// radius of lane 0 and distance between lane centre lines.
  final double? innerRadiusMeters;
  final double? laneSpacingMeters;

  /// Rough sections (ADR-0018): how rough the ground is, 0..1, when given.
  final double? roughness;

  /// Obstacle sections (ADR-0018): the obstacles lying on it, when given.
  final List<TrackObstacle> obstacles;
}

final class TrackDefinition {
  const TrackDefinition({
    required this.trackId,
    required this.laps,
    required this.sections,
    this.laneCount,
  });

  final String trackId;
  final int laps;
  final List<TrackSection> sections;

  /// Lanes of the track, when given; otherwise the widest section counts.
  final int? laneCount;

  /// Lanes to draw: [laneCount], or the most lanes any section opens.
  int get lanes =>
      laneCount ??
      sections.fold(0, (most, s) => s.laneCount > most ? s.laneCount : most);

  /// Spacing of lane centre lines for drawing: the first turn's, else 1.5 m.
  double get laneSpacingMeters {
    for (final s in sections) {
      final spacing = s.laneSpacingMeters;
      if (s.kind == SectionKind.turn && spacing != null) return spacing;
    }
    return 1.5;
  }

  /// Length of one lap along the reference line.
  double get lapLengthMeters =>
      sections.fold(0.0, (sum, section) => sum + section.lengthMeters);

  double get raceLengthMeters => lapLengthMeters * laps;
}

final class CrewBegin {
  const CrewBegin({
    required this.crewId,
    required this.driverId,
    required this.horseIds,
    required this.startLane,
    required this.controlMode,
  });

  final String crewId;
  final String driverId;
  final List<String> horseIds;
  final int startLane;
  final ControlMode controlMode;

  /// Horses per crew: 1, 2 or 4.
  int get category => horseIds.length;
}

final class PresentationBegin extends PresentationFrame {
  const PresentationBegin({
    required this.raceId,
    required this.scope,
    required this.tickDurationUs,
    required this.track,
    required this.crews,
  });

  final String raceId;
  final Scope scope;
  final int tickDurationUs;
  final TrackDefinition track;

  /// Ordered by crewId.
  final List<CrewBegin> crews;
}

final class CrewPresentation {
  const CrewPresentation({
    required this.crewId,
    required this.lap,
    required this.sectionId,
    required this.progressMeters,
    required this.lateralMeters,
    required this.speedMps,
    required this.state,
    required this.badges,
    this.place,
    this.lane,
    this.targetLane,
    this.laneChange,
    this.debug,
  });

  final String crewId;
  final int lap;
  final String sectionId;

  /// Along lane 0 since the start line, laps included; negative on the
  /// start grid behind the line.
  final double progressMeters;

  /// Signed, outward positive: lane times lane spacing, for drawing.
  final double lateralMeters;

  /// Lane model, when the race has one: the lane it is in (the one it left
  /// while changing), the lane it changes to and how far the change got.
  final int? lane;
  final int? targetLane;
  final double? laneChange;
  final double speedMps;
  final CrewState state;
  final int? place;
  final List<String> badges;

  /// Hidden values; only in debug scope, or in player scope for a crew the
  /// player drives.
  final Map<String, Object?>? debug;

  CrewPresentation copyWith({double? progressMeters, double? lateralMeters}) =>
      CrewPresentation(
        crewId: crewId,
        lap: lap,
        sectionId: sectionId,
        progressMeters: progressMeters ?? this.progressMeters,
        lateralMeters: lateralMeters ?? this.lateralMeters,
        speedMps: speedMps,
        state: state,
        badges: badges,
        place: place,
        lane: lane,
        targetLane: targetLane,
        laneChange: laneChange,
        debug: debug,
      );
}

/// Durable: enough to redraw the whole frame.
final class PresentationSnapshot extends PresentationFrame {
  const PresentationSnapshot({
    required this.revision,
    required this.tick,
    required this.status,
    required this.crews,
  });

  final int revision;
  final int tick;
  final SessionStatus status;

  /// Every crew of begin, ordered by crewId.
  final List<CrewPresentation> crews;
}

/// One-shot: may be lost without harm.
final class PresentationEffect extends PresentationFrame {
  const PresentationEffect({
    required this.sequence,
    required this.effectId,
    required this.tick,
    required this.subjects,
    this.sectionId,
  });

  final int sequence;
  final String effectId;
  final int tick;
  final List<String> subjects;
  final String? sectionId;
}

final class PresentationEnd extends PresentationFrame {
  const PresentationEnd({required this.reason});

  final EndReason reason;
}
