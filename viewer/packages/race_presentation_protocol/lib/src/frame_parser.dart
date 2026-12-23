import 'dart:convert';

import 'frames.dart';
import 'utf8_order.dart';

/// Reader error codes of the contract's "Reader rules and errors" table.
enum ProtocolErrorCode {
  malformedFrame('malformed_frame'),
  frameTooLarge('frame_too_large'),
  missingBegin('missing_begin'),
  unsupportedVersion('unsupported_version'),
  unknownFrameKind('unknown_frame_kind'),
  invalidFrame('invalid_frame'),
  invalidOrder('invalid_order');

  const ProtocolErrorCode(this.wire);

  /// Code as the contract spells it.
  final String wire;
}

final class ProtocolException implements Exception {
  const ProtocolException(this.code, this.field, this.message);

  final ProtocolErrorCode code;

  /// Path of the offending field, empty for whole-frame errors.
  final String field;
  final String message;

  @override
  String toString() =>
      'ProtocolException(${code.wire}${field.isEmpty ? '' : ' at $field'}: $message)';
}

/// Decodes one line into its JSON object. Throws `malformed_frame` when the
/// line is not JSON or not an object.
Map<String, Object?> decodeFrameObject(String line) {
  final Object? decoded;
  try {
    decoded = jsonDecode(line);
  } on FormatException catch (error) {
    throw ProtocolException(
      ProtocolErrorCode.malformedFrame,
      '',
      error.message,
    );
  }
  if (decoded is! Map<String, Object?>) {
    throw const ProtocolException(
      ProtocolErrorCode.malformedFrame,
      '',
      'frame must be a JSON object',
    );
  }
  return decoded;
}

/// The `kind` of a decoded frame when it is a string, otherwise null. Lets
/// the reader report ordering errors before shape errors of the same line.
String? frameKind(Map<String, Object?> object) {
  final kind = object['kind'];
  return kind is String ? kind : null;
}

/// Parses one line into a frame. Checks shape and value ranges of a single
/// frame; ordering and cross-frame rules belong to the stream reader.
PresentationFrame parseFrame(String line) =>
    parseFrameObject(decodeFrameObject(line));

/// Parses an already decoded frame object (see [decodeFrameObject]).
PresentationFrame parseFrameObject(Map<String, Object?> object) {
  final frame = _Fields(object, '');
  final kind = frame.string('kind');
  switch (kind) {
    case 'begin':
      return _parseBegin(frame);
    case 'snapshot':
      return _parseSnapshot(frame);
    case 'effect':
      return _parseEffect(frame);
    case 'end':
      return PresentationEnd(reason: frame.enumValue('reason', _endReasons));
    default:
      throw ProtocolException(
        ProtocolErrorCode.unknownFrameKind,
        'kind',
        'unknown frame kind "$kind"',
      );
  }
}

PresentationBegin _parseBegin(_Fields frame) {
  final protocol = frame.string('protocol');
  final version = frame.raw('schemaVersion');
  if (protocol != protocolName || version != protocolSchemaVersion) {
    throw ProtocolException(
      ProtocolErrorCode.unsupportedVersion,
      'schemaVersion',
      'expected $protocolName version $protocolSchemaVersion',
    );
  }
  final track = frame.object('track');
  final sectionIds = <String>{};
  final obstacleIds = <String>{};
  final sections = track.objects('sections', (section) {
    final laneCount = section.integer('laneCount');
    if (laneCount < 1 || laneCount > 32) {
      section.fail('laneCount', 'must be 1..32');
    }
    final length = section.number('lengthMeters');
    if (length <= 0) section.fail('lengthMeters', 'must be positive');
    final sectionId = section.id('sectionId');
    if (!sectionIds.add(sectionId)) {
      section.fail('sectionId', 'duplicate section');
    }
    double? positive(String key) {
      if (!section.present(key)) return null;
      final value = section.number(key);
      return value > 0 ? value : section.fail(key, 'must be positive');
    }

    double? roughness;
    if (section.present('roughness')) {
      // 0 means no roughness, as when the field is absent.
      final value = section.number('roughness');
      if (value < 0 || value > 1) section.fail('roughness', 'must be 0..1');
      roughness = value > 0 ? value : null;
    }
    final obstacles = section.present('obstacles')
        ? section.objects('obstacles', (obstacle) {
            final obstacleId = obstacle.id('obstacleId');
            if (!obstacleIds.add(obstacleId)) {
              obstacle.fail('obstacleId', 'duplicate obstacle');
            }
            final at = obstacle.number('atFraction');
            if (at < 0 || at > 1) obstacle.fail('atFraction', 'must be 0..1');
            final lanes = obstacle.integers('lanes');
            if (lanes.isEmpty) {
              obstacle.fail('lanes', 'needs at least one lane');
            }
            if (lanes.toSet().length != lanes.length) {
              obstacle.fail('lanes', 'lanes must not repeat');
            }
            for (final lane in lanes) {
              if (lane >= laneCount) {
                obstacle.fail('lanes', 'must be open lanes of the section');
              }
            }
            return TrackObstacle(
              obstacleId: obstacleId,
              atFraction: at,
              lanes: lanes,
            );
          })
        : const <TrackObstacle>[];
    return TrackSection(
      sectionId: sectionId,
      kind: section.enumValue('kind', _sectionKinds),
      lengthMeters: length,
      laneCount: laneCount,
      innerRadiusMeters: positive('innerRadiusMeters'),
      laneSpacingMeters: positive('laneSpacingMeters'),
      roughness: roughness,
      obstacles: obstacles,
    );
  });
  final trackLanes = track.present('laneCount')
      ? track.integer('laneCount')
      : null;
  if (trackLanes != null && (trackLanes < 1 || trackLanes > 32)) {
    track.fail('laneCount', 'must be 1..32');
  }
  for (var i = 0; i < sections.length; i++) {
    if (trackLanes != null && sections[i].laneCount > trackLanes) {
      track.fail('sections[$i].laneCount', 'must not exceed track.laneCount');
    }
  }
  if (sections.isEmpty) track.fail('sections', 'needs at least one section');
  final laps = track.integer('laps');
  if (laps < 1) track.fail('laps', 'must be positive');
  final crews = frame.objects(
    'crews',
    (crew) => CrewBegin(
      crewId: crew.id('crewId'),
      driverId: crew.id('driverId'),
      horseIds: crew.ids('horseIds'),
      startLane: crew.integer('startLane'),
      controlMode: crew.enumValue('controlMode', _controlModes),
    ),
  );
  if (crews.isEmpty) frame.fail('crews', 'needs at least one crew');
  final startLanes =
      trackLanes ?? (sections.isEmpty ? 0 : sections.first.laneCount);
  for (var i = 0; i < crews.length; i++) {
    final horses = crews[i].horseIds;
    if (horses.isEmpty || horses.length > 4) {
      frame.fail('crews[$i].horseIds', 'must hold 1..4 horses');
    }
    if (horses.toSet().length != horses.length) {
      frame.fail('crews[$i].horseIds', 'duplicate horse');
    }
    if (crews[i].startLane >= startLanes) {
      frame.fail(
        'crews[$i].startLane',
        'must be less than the lanes of the track',
      );
    }
    if (i > 0 && compareUtf8(crews[i - 1].crewId, crews[i].crewId) >= 0) {
      frame.fail(
        'crews[$i].crewId',
        'crews must be strictly ordered by crewId',
      );
    }
  }
  final tick = frame.integer('tickDurationUs');
  if (tick < 1 || tick > 1000000) {
    frame.fail('tickDurationUs', 'must be 1..1000000');
  }
  return PresentationBegin(
    raceId: frame.id('raceId'),
    scope: frame.present('scope')
        ? frame.enumValue('scope', _scopes)
        : Scope.public,
    tickDurationUs: tick,
    track: TrackDefinition(
      trackId: track.id('trackId'),
      laps: laps,
      sections: sections,
      laneCount: trackLanes,
    ),
    crews: crews,
  );
}

PresentationSnapshot _parseSnapshot(_Fields frame) {
  final crews = frame.objects('crews', (crew) {
    final lap = crew.integer('lap');
    if (lap < 1) crew.fail('lap', 'laps start at 1');
    final badges = crew.ids('badges');
    if (badges.toSet().length != badges.length) {
      crew.fail('badges', 'duplicate badge');
    }
    // Negative on the start grid behind the line.
    final progress = crew.number('progressMeters');
    final speed = crew.number('speedMps');
    if (speed < 0) crew.fail('speedMps', 'must be non-negative');
    final place = crew.present('place') ? crew.integer('place') : null;
    if (place != null && place < 1) crew.fail('place', 'places start at 1');
    final debug = crew.present('debug') ? crew.object('debug').map : null;
    if (debug != null) {
      for (final entry in debug.entries) {
        if (entry.value is! num &&
            entry.value is! String &&
            entry.value is! bool) {
          crew.fail(
            'debug.${entry.key}',
            'must be a number, string or boolean',
          );
        }
      }
    }
    final lane = crew.present('lane') ? crew.integer('lane') : null;
    final targetLane = crew.present('targetLane')
        ? crew.integer('targetLane')
        : null;
    if (targetLane != null && lane == null) {
      crew.fail('targetLane', 'needs lane');
    }
    final laneChange = crew.present('laneChange')
        ? crew.number('laneChange')
        : null;
    if (laneChange != null &&
        (targetLane == null || laneChange < 0 || laneChange > 1)) {
      crew.fail('laneChange', 'needs targetLane and must be 0..1');
    }
    return CrewPresentation(
      crewId: crew.id('crewId'),
      lap: lap,
      sectionId: crew.id('sectionId'),
      progressMeters: progress,
      lateralMeters: crew.number('lateralMeters'),
      speedMps: speed,
      state: crew.enumValue('state', _crewStates),
      badges: badges,
      place: place,
      lane: lane,
      targetLane: targetLane,
      laneChange: laneChange,
      debug: debug,
    );
  });
  return PresentationSnapshot(
    revision: frame.integer('revision'),
    tick: frame.integer('tick'),
    status: frame.enumValue('status', _statuses),
    crews: crews,
  );
}

PresentationEffect _parseEffect(_Fields frame) => PresentationEffect(
  sequence: frame.integer('sequence'),
  effectId: frame.id('effectId'),
  tick: frame.integer('tick'),
  subjects: frame.ids('subjects'),
  sectionId: frame.present('sectionId') ? frame.id('sectionId') : null,
);

const _scopes = {
  'public': Scope.public,
  'player': Scope.player,
  'debug': Scope.debug,
};
const _sectionKinds = {
  'straight': SectionKind.straight,
  'turn': SectionKind.turn,
  'rough': SectionKind.rough,
  'obstacle': SectionKind.obstacle,
  'narrow': SectionKind.narrow,
};
const _controlModes = {
  'automatic': ControlMode.automatic,
  'player_driver': ControlMode.playerDriver,
  'owner_observed': ControlMode.ownerObserved,
};
const _statuses = {
  'ready': SessionStatus.ready,
  'running': SessionStatus.running,
  'waiting_for_input': SessionStatus.waitingForInput,
  'completed': SessionStatus.completed,
  'faulted': SessionStatus.faulted,
  'aborted': SessionStatus.aborted,
};
const _crewStates = {
  'racing': CrewState.racing,
  'finished': CrewState.finished,
  'dnf': CrewState.dnf,
  'withdrawn': CrewState.withdrawn,
  'incapacitated': CrewState.incapacitated,
};
const _endReasons = {
  'completed': EndReason.completed,
  'faulted': EndReason.faulted,
  'aborted': EndReason.aborted,
  'stopped': EndReason.stopped,
};

/// Typed access to one JSON object with field paths in errors.
/// Unknown fields are ignored (additive changes keep the version).
final class _Fields {
  _Fields(this._map, this._path);

  final Map<String, Object?> _map;
  final String _path;

  String _at(String key) => _path.isEmpty ? key : '$_path.$key';

  Never fail(String key, String message) => throw ProtocolException(
    ProtocolErrorCode.invalidFrame,
    _at(key),
    message,
  );

  Map<String, Object?> get map => _map;

  /// The field is in the object. A present `null` is still present, so the
  /// typed accessors refuse it, as the JSON Schema does.
  bool present(String key) => _map.containsKey(key);

  Object? raw(String key) => _map[key];

  Object _required(String key) {
    if (!_map.containsKey(key)) fail(key, 'missing field');
    return _map[key] ?? fail(key, 'must not be null');
  }

  String string(String key) {
    final value = _required(key);
    return value is String ? value : fail(key, 'must be a string');
  }

  String id(String key) {
    final value = string(key);
    return value.isEmpty ? fail(key, 'must not be empty') : value;
  }

  int integer(String key) {
    final Object raw = _required(key);
    // JSON Schema counts 5.0 as an integer; so does the reader.
    final value = switch (raw) {
      final int whole => whole,
      final double real when real.isFinite && real == real.truncateToDouble() =>
        real.toInt(),
      _ => fail(key, 'must be an integer'),
    };
    if (value < 0) fail(key, 'must be non-negative');
    if (value > maxExactInteger) fail(key, 'exceeds 2^53 - 1');
    return value;
  }

  double number(String key) {
    final value = _required(key);
    if (value is! num) fail(key, 'must be a number');
    final result = value.toDouble();
    return result.isFinite ? result : fail(key, 'must be finite');
  }

  T enumValue<T>(String key, Map<String, T> values) {
    final value = string(key);
    return values[value] ?? fail(key, 'unknown value "$value"');
  }

  _Fields object(String key) {
    final value = _required(key);
    return value is Map<String, Object?>
        ? _Fields(value, _at(key))
        : fail(key, 'must be an object');
  }

  List<String> ids(String key) {
    final value = _required(key);
    if (value is! List<Object?>) fail(key, 'must be an array');
    return List.unmodifiable([
      for (var i = 0; i < value.length; i++)
        switch (value[i]) {
          final String text when text.isNotEmpty => text,
          _ => fail('$key[$i]', 'must be a non-empty string'),
        },
    ]);
  }

  List<int> integers(String key) {
    final value = _required(key);
    if (value is! List<Object?>) fail(key, 'must be an array');
    return List.unmodifiable([
      for (var i = 0; i < value.length; i++)
        switch (value[i]) {
          final int whole when whole >= 0 && whole <= maxExactInteger => whole,
          final double real
              when real.isFinite &&
                  real >= 0 &&
                  real == real.truncateToDouble() =>
            real.toInt(),
          _ => fail('$key[$i]', 'must be a non-negative integer'),
        },
    ]);
  }

  List<T> objects<T>(String key, T Function(_Fields item) parse) {
    final value = _required(key);
    if (value is! List<Object?>) fail(key, 'must be an array');
    return List.unmodifiable([
      for (var i = 0; i < value.length; i++)
        switch (value[i]) {
          final Map<String, Object?> item => parse(
            _Fields(item, '${_at(key)}[$i]'),
          ),
          _ => fail('$key[$i]', 'must be an object'),
        },
    ]);
  }
}
