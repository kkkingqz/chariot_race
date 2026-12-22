/// Frames of race-presentation/1 (docs/contracts/PRESENTATION.md).
///
/// Immutable value types. Units: metres, metres per second, microseconds,
/// logical ticks. IDs are opaque case-sensitive strings.
library;

const String protocolName = 'race-presentation';
const int protocolSchemaVersion = 1;

/// Largest integer a JSON reader on every platform holds exactly.
const int maxExactInteger = 9007199254740991;

enum Scope { public, debug }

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

final class TrackSection {
  const TrackSection({
    required this.sectionId,
    required this.kind,
    required this.lengthMeters,
    required this.laneCount,
  });

  final String sectionId;
  final SectionKind kind;
  final double lengthMeters;
  final int laneCount;
}

final class TrackDefinition {
  const TrackDefinition({
    required this.trackId,
    required this.laps,
    required this.sections,
  });

  final String trackId;
  final int laps;
  final List<TrackSection> sections;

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
    this.debug,
  });

  final String crewId;
  final int lap;
  final String sectionId;
  final double progressMeters;

  /// Signed, outward positive. Provisional in v1 (see the contract).
  final double lateralMeters;
  final double speedMps;
  final CrewState state;
  final int? place;
  final List<String> badges;

  /// Hidden values; present only when the stream scope is debug.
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
