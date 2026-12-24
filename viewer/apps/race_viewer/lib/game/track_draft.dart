import 'dart:math' as math;

/// Section kinds the pre-start window builds tracks from (ADR-0018, GDD §21).
enum DraftKind { straight, turn, rough, obstacle, narrow }

/// One section of a track being built (H1, ADR-0023).
final class SectionDraft {
  SectionDraft(
    this.kind, {
    this.lengthMeters = 40,
    this.radiusMeters = 30,
    this.roughness = 0.5,
    this.openLanes = 3,
    Set<int>? obstacleLanes,
    this.raw,
  }) : obstacleLanes = obstacleLanes ?? {0};

  /// The roster's own section while nobody changed it: written back as it
  /// is, so details the window does not edit (several obstacles, their
  /// places, a straight with lanes closed, a turn of another angle) are kept.
  Map<String, Object?>? raw;

  DraftKind kind;

  /// Along the innermost lane. A turn's length follows from its radius: a
  /// half circle, π × radius.
  double lengthMeters;

  /// Turns: radius of the innermost lane.
  double radiusMeters;

  /// Rough ground: 0..1.
  double roughness;

  /// Narrowing: lanes left open, innermost first.
  int openLanes;

  /// Obstacle: the lanes the obstacle lies on (it lies halfway along).
  Set<int> obstacleLanes;

  double get length => switch (raw?['lengthMeters']) {
    final num given => given.toDouble(),
    _ => kind == DraftKind.turn ? math.pi * radiusMeters : lengthMeters,
  };

  /// Called before any change: the section is the window's from now on.
  void touch() => raw = null;

  SectionDraft copy() => SectionDraft(
    kind,
    lengthMeters: lengthMeters,
    radiusMeters: radiusMeters,
    roughness: roughness,
    openLanes: openLanes,
    obstacleLanes: {...obstacleLanes},
    raw: raw,
  );
}

/// A track built in the pre-start window: a closed loop of sections with
/// exactly two half-circle turns; the first and the last section are
/// straights, and the finish line lies between them (owner, 2026-12-24).
/// [toJson] gives a race-roster track the host checks with the race's own
/// rules (ADR-0023).
final class TrackDraft {
  TrackDraft({
    required this.name,
    required this.laneCount,
    required this.laps,
    required this.sections,
    this.presetId,
  });

  /// A random track: straights at both ends of the home side, two turns of
  /// the same radius, a back side of two to four sections, rough ground,
  /// an obstacle or a narrowing among them; both sides as long as each other
  /// so the loop closes on the map.
  factory TrackDraft.random(int seed, {int laneCount = 4}) {
    final rng = math.Random(seed);
    double len(int min, int max) =>
        10.0 * (min ~/ 10 + rng.nextInt((max - min) ~/ 10 + 1));
    SectionDraft special() {
      final kind = const [
        DraftKind.rough,
        DraftKind.obstacle,
        DraftKind.narrow,
      ][rng.nextInt(3)];
      final lane = rng.nextInt(laneCount);
      return SectionDraft(
        kind,
        lengthMeters: len(30, 70),
        roughness: (3 + rng.nextInt(6)) / 10,
        openLanes: math.max(1, laneCount - 1 - rng.nextInt(2)),
        obstacleLanes: {
          lane,
          if (rng.nextBool() && lane + 1 < laneCount) lane + 1,
        },
      );
    }

    SectionDraft straight(int min, int max) =>
        SectionDraft(DraftKind.straight, lengthMeters: len(min, max));
    final radius = 20.0 + 5 * rng.nextInt(4);
    final back = [
      for (var i = 0, n = 2 + rng.nextInt(3); i < n; i++)
        i.isEven || rng.nextBool() ? special() : straight(30, 60),
    ];
    final first = straight(40, 80);
    final before = [if (rng.nextInt(3) == 0) special()];
    final after = [if (rng.nextInt(3) == 0) special()];
    final last = straight(40, 80);
    final draft = TrackDraft(
      name: 'Случайная трасса',
      laneCount: laneCount,
      laps: 2,
      sections: [
        first,
        ...before,
        SectionDraft(DraftKind.turn, radiusMeters: radius),
        ...back,
        SectionDraft(DraftKind.turn, radiusMeters: radius),
        ...after,
        last,
      ],
    );
    // Even sides: straights on the shorter side take up the difference, up
    // to the longest section allowed, then one more straight joins them.
    var gap = draft.backLength - draft.homeLength;
    void grow(List<SectionDraft> straights, int insertAt) {
      for (final s in straights) {
        if (gap <= 0) return;
        final add = math.min(gap, maxLength - s.lengthMeters);
        s.lengthMeters += add;
        gap -= add;
      }
      while (gap > 0) {
        final add = math.min(gap, maxLength);
        draft.sections.insert(
          insertAt,
          SectionDraft(DraftKind.straight, lengthMeters: add),
        );
        gap -= add;
      }
    }

    if (gap > 0) {
      grow([last, first], draft.sections.length - 1);
    } else if (gap < 0) {
      gap = -gap;
      grow([
        for (final s in back)
          if (s.kind == DraftKind.straight) s,
      ], draft._turnIndexes.last);
    }
    return draft;
  }

  /// A roster track to edit. Kinds the window cannot build, or turns that
  /// are not two half circles, are kept as close as possible; [problems]
  /// says what still has to change.
  factory TrackDraft.fromRoster(
    String trackId,
    String name,
    int laps,
    int laneCount,
    List<Map<String, Object?>> sections,
  ) {
    double number(Map<String, Object?> s, String key, double or) =>
        (s[key] as num?)?.toDouble() ?? or;
    return TrackDraft(
      name: name,
      laneCount: laneCount,
      laps: laps,
      presetId: trackId,
      sections: [
        for (final s in sections)
          (switch (s['kind']) {
            'turn' => SectionDraft(
              DraftKind.turn,
              radiusMeters: number(s, 'innerRadiusMeters', 30),
            ),
            'rough' => SectionDraft(
              DraftKind.rough,
              lengthMeters: number(s, 'lengthMeters', 40),
              roughness: number(s, 'roughness', 0),
            ),
            'obstacle' => SectionDraft(
              DraftKind.obstacle,
              lengthMeters: number(s, 'lengthMeters', 40),
              obstacleLanes: {
                for (final o in (s['obstacles'] as List<Object?>? ?? const []))
                  if (o is Map<String, Object?>)
                    for (final lane
                        in (o['lanes'] as List<Object?>? ?? const []))
                      if (lane is int) lane,
              },
            ),
            'narrow' => SectionDraft(
              DraftKind.narrow,
              lengthMeters: number(s, 'lengthMeters', 40),
              openLanes: (s['laneCount'] as int?) ?? laneCount - 1,
            ),
            _ => SectionDraft(
              DraftKind.straight,
              lengthMeters: number(s, 'lengthMeters', 40),
            ),
          })..raw = s,
      ],
    );
  }

  String name;
  int laneCount;

  /// The track's default laps.
  int laps;
  final List<SectionDraft> sections;

  /// The roster track this one is, while unchanged; null once edited or for
  /// a random track.
  String? presetId;

  static const minLanes = 2;
  static const maxLanes = 6;
  static const minLength = 10.0;
  static const maxLength = 200.0;

  /// The ID the race gets for this track.
  String get trackId =>
      presetId ??
      (name == 'Случайная трасса' ? 'track.random' : 'track.custom');

  TrackDraft copy() => TrackDraft(
    name: name,
    laneCount: laneCount,
    laps: laps,
    presetId: presetId,
    sections: [for (final s in sections) s.copy()],
  );

  List<int> get _turnIndexes => [
    for (final (i, s) in sections.indexed)
      if (s.kind == DraftKind.turn) i,
  ];

  /// Sections between the two turns.
  double get backLength {
    final t = _turnIndexes;
    if (t.length != 2) return 0;
    return [for (var i = t[0] + 1; i < t[1]; i++) sections[i].length]
        .fold(0.0, (a, b) => a + b);
  }

  /// Sections after the second turn and before the first: the home side,
  /// across the finish line.
  double get homeLength {
    final t = _turnIndexes;
    if (t.length != 2) return 0;
    return [
      for (var i = 0; i < sections.length; i++)
        if (i < t[0] || i > t[1]) sections[i].length,
    ].fold(0.0, (a, b) => a + b);
  }

  double get lapLength => sections.fold(0.0, (a, s) => a + s.length);

  /// The window may change this section's kind or remove it: not the first
  /// or last straight, not a turn.
  bool isFixed(int index) =>
      index == 0 ||
      index == sections.length - 1 ||
      sections[index].kind == DraftKind.turn;

  /// Called after any change: the track is no longer the roster's.
  void edited() {
    if (presetId == null) return;
    presetId = null;
    name = '$name (изменена)';
  }

  void insertAfter(int index, DraftKind kind) {
    if (kind == DraftKind.turn || index >= sections.length - 1) return;
    sections.insert(
      index + 1,
      SectionDraft(
        kind,
        openLanes: math.max(1, laneCount - 1),
        obstacleLanes: {0},
      ),
    );
    edited();
  }

  void remove(int index) {
    if (isFixed(index)) return;
    sections.removeAt(index);
    edited();
  }

  void setKind(int index, DraftKind kind) {
    if (isFixed(index) || kind == DraftKind.turn) return;
    final s = sections[index]
      ..touch()
      ..kind = kind;
    _fitLanes(s);
    edited();
  }

  /// Open lanes and obstacle lanes within the track's lanes.
  void _fitLanes(SectionDraft s) {
    s.openLanes = s.openLanes.clamp(1, math.max(1, laneCount - 1));
    s.obstacleLanes = {
      for (final lane in s.obstacleLanes)
        if (lane < laneCount) lane,
    };
    if (s.obstacleLanes.isEmpty) s.obstacleLanes = {0};
  }

  void setLaneCount(int lanes) {
    final next = lanes.clamp(minLanes, maxLanes);
    if (next == laneCount) return;
    laneCount = next;
    for (final s in sections) {
      s.touch();
      _fitLanes(s);
    }
    edited();
  }

  /// What keeps the track from being raced, in words; empty: fine.
  List<String> problems() {
    // An unchanged roster track goes by its ID: the host judges it.
    if (presetId != null) return const [];
    final out = <String>[];
    if (sections.length < 4) out.add('Трасса: нужно хотя бы четыре участка.');
    if (sections.isEmpty) return out;
    if (sections.first.kind != DraftKind.straight) {
      out.add('Трасса: первый участок должен быть прямой.');
    }
    if (sections.last.kind != DraftKind.straight) {
      out.add('Трасса: последний участок должен быть прямой.');
    }
    if (_turnIndexes.length != 2) {
      out.add('Трасса: нужно ровно два поворота.');
    }
    for (final (i, s) in sections.indexed) {
      final n = i + 1;
      if (s.kind == DraftKind.turn) {
        if (s.radiusMeters < 10) out.add('Участок $n: радиус не меньше 10 м.');
      } else if (s.lengthMeters < minLength || s.lengthMeters > maxLength) {
        out.add(
          'Участок $n: длина от ${minLength.round()} до ${maxLength.round()} м.',
        );
      }
      if (s.kind == DraftKind.narrow &&
          (s.openLanes < 1 || s.openLanes >= laneCount)) {
        out.add(
          laneCount <= 2
              ? 'Участок $n: в сужении открыта одна дорожка.'
              : 'Участок $n: в сужении открыто от 1 до ${laneCount - 1} дорожек.',
        );
      }
      if (s.kind == DraftKind.obstacle &&
          (s.obstacleLanes.isEmpty ||
              s.obstacleLanes.any((l) => l < 0 || l >= laneCount))) {
        out.add(
          'Участок $n: препятствие должно лежать хотя бы на одной дорожке.',
        );
      }
    }
    return out;
  }

  /// The two sides differ by more than a metre: the map stretches the
  /// track to close the loop (the race itself does not care).
  bool get sidesUneven =>
      _turnIndexes.length == 2 && (homeLength - backLength).abs() > 1;

  /// A race-roster track (docs/contracts/CONTENT.md) for the setup's `track`.
  Map<String, Object?> toJson() {
    final ids = <String, int>{};
    final taken = {
      for (final s in sections)
        if (s.raw?['sectionId'] case final String id) id,
    };
    String idFor(DraftKind kind) {
      while (true) {
        final n = (ids[kind.name] ?? 0) + 1;
        ids[kind.name] = n;
        final id = '${kind.name}.$n';
        if (taken.add(id)) return id;
      }
    }

    return {
      'trackId': trackId,
      'name': name,
      'laps': laps,
      'laneCount': laneCount,
      'sections': [
        for (final s in sections)
          if (s.raw case final raw?)
            raw
          else
            () {
              final id = idFor(s.kind);
              return {
                'sectionId': id,
                'kind': s.kind.name,
                'lengthMeters': _round(s.length),
                'laneCount': s.kind == DraftKind.narrow
                    ? s.openLanes
                    : laneCount,
                if (s.kind == DraftKind.turn) ...{
                  'innerRadiusMeters': s.radiusMeters,
                  'laneSpacingMeters': 1.5,
                },
                if (s.kind == DraftKind.rough) 'roughness': s.roughness,
                if (s.kind == DraftKind.obstacle)
                  'obstacles': [
                    {
                      'obstacleId': 'obstacle.$id',
                      'atFraction': 0.5,
                      'lanes': [...s.obstacleLanes]..sort(),
                    },
                  ],
              };
            }(),
      ],
    };
  }

  static double _round(double v) => (v * 1000).roundToDouble() / 1000;
}
