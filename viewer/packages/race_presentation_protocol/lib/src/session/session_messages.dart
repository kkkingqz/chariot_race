import 'dart:convert';

/// race-session/1 (stage G3, ADR-0020, docs/contracts/SESSION.md): the
/// commands a game window sends to `race-cli serve`, one JSON object per
/// line, and the session messages the host answers with between the
/// race-presentation/1 frames of each race.

/// A command to the host. [encode] gives its line without the newline.
sealed class SessionCommand {
  const SessionCommand();

  /// The `cmd` name, as in the host's replies (session.accepted,
  /// session.rejected).
  String get name;
  Map<String, Object?> toJson();
  String encode() => jsonEncode(toJson());
}

/// Starts a race from [setup], a race-setup document (kind "race-setup",
/// docs/contracts/CONTENT.md) for the roster the host holds. A race in
/// progress ends first (its stream ends as aborted).
final class StartCommand extends SessionCommand {
  const StartCommand(this.setup);
  final Map<String, Object?> setup;
  @override
  String get name => 'start';
  @override
  Map<String, Object?> toJson() => {'cmd': 'start', 'setup': setup};
}

/// Runs up to [ticks] ticks (at least 1) with a snapshot after each; stops
/// early at a player decision or the end of the race.
final class StepCommand extends SessionCommand {
  StepCommand(this.ticks) {
    if (ticks < 1) throw ArgumentError.value(ticks, 'ticks', 'at least 1');
  }
  final int ticks;
  @override
  String get name => 'step';
  @override
  Map<String, Object?> toJson() => {'cmd': 'step', 'ticks': ticks};
}

/// The player's answer to a pending decision: a driver action.
final class ActionCommand extends SessionCommand {
  const ActionCommand(this.crewId, this.actionId);
  final String crewId;
  final String actionId;
  @override
  String get name => 'action';
  @override
  Map<String, Object?> toJson() => {
    'cmd': 'action',
    'crewId': crewId,
    'value': actionId,
  };
}

/// The owner's signal to a crew; it lasts until another one replaces it.
enum OwnerSignal { push, hold, careful, none, withdraw }

final class SignalCommand extends SessionCommand {
  const SignalCommand(this.crewId, this.signal);
  final String crewId;
  final OwnerSignal signal;
  @override
  String get name => 'signal';
  @override
  Map<String, Object?> toJson() => {
    'cmd': 'signal',
    'crewId': crewId,
    'value': signal.name,
  };
}

/// Ends the session; an open race ends as aborted and the host exits.
final class QuitCommand extends SessionCommand {
  const QuitCommand();
  @override
  String get name => 'quit';
  @override
  Map<String, Object?> toJson() => {'cmd': 'quit'};
}

/// A session line that does not follow race-session/1.
final class SessionProtocolException implements Exception {
  const SessionProtocolException(this.message);
  final String message;
  @override
  String toString() => 'SessionProtocolException: $message';
}

/// A message of the host (kind "session.*").
sealed class SessionMessage {
  const SessionMessage();
}

/// The first line of the session: the roster the host holds and the
/// window's default step.
final class SessionHello extends SessionMessage {
  const SessionHello({
    required this.schemaVersion,
    required this.stepTicks,
    required this.roster,
    required this.fullRoster,
  });
  final int schemaVersion;
  final int stepTicks;

  /// The roster for choosing a race. Outside debug scope the host sends
  /// names, choices, characters' values and relationships (H3, H4: the
  /// pre-start window edits them), never anything of a race in progress.
  final RosterSummary roster;

  /// The host sent the whole roster ([RosterSummary.raw]); only with
  /// `--scope debug`.
  final bool fullRoster;
}

/// A race started; its race-presentation/1 stream (begin first) follows.
final class SessionStarted extends SessionMessage {
  const SessionStarted({
    required this.raceId,
    required this.tickDurationUs,
    required this.playerCrews,
  });
  final String raceId;
  final int tickDurationUs;

  /// Crews whose driver the player controls (controlMode player_driver).
  final List<String> playerCrews;
}

/// One option of a decision: a driver action and whether it is open now.
final class DecisionOption {
  const DecisionOption({
    required this.actionId,
    required this.available,
    this.failed,
    this.utility,
  });
  final String actionId;
  final bool available;

  /// The requirement that does not hold, when [available] is false.
  final String? failed;

  /// The policy's rating of the option (a hint for the player).
  final double? utility;
}

/// A player crew's decision is due; the race waits for its action.
final class SessionDecision extends SessionMessage {
  const SessionDecision({
    required this.tick,
    required this.crewId,
    required this.options,
  });
  final int tick;
  final String crewId;
  final List<DecisionOption> options;
}

enum PauseReason {
  /// The step's ticks ran (or a race just started).
  step,

  /// A player decision waits.
  decision,
  completed,
  faulted,
}

/// The host is waiting for the next command at [tick].
final class SessionPaused extends SessionMessage {
  const SessionPaused(this.tick, this.reason);
  final int tick;
  final PauseReason reason;
}

final class SessionAccepted extends SessionMessage {
  const SessionAccepted(this.cmd);
  final String cmd;
}

/// A command was refused; nothing changed. [reason] is a code
/// (docs/contracts/SESSION.md), [issues] human-readable details.
final class SessionRejected extends SessionMessage {
  const SessionRejected(this.cmd, this.reason, this.issues);
  final String cmd;
  final String reason;
  final List<String> issues;
}

/// The race's outcome document (race-outcome, RACE_API.md).
final class SessionOutcome extends SessionMessage {
  const SessionOutcome(this.outcome);
  final Map<String, Object?> outcome;

  /// The outcome's result: finished, stopped_by_crash...
  String? get result => outcome['result'] as String?;
}

/// What a window needs of the roster to offer a race: names and choices.
/// [raw] is the roster object as the host sent it (public view or whole).
final class RosterSummary {
  const RosterSummary({
    required this.rosterId,
    required this.drivers,
    required this.horses,
    required this.chariots,
    required this.tracks,
    required this.raceTypes,
    required this.raw,
    this.components = const [],
    this.values = const {},
    this.skillList = const [],
    this.traitList = const [],
    this.relations = const {},
  });
  final String rosterId;
  final List<RosterEntry> drivers;
  final List<RosterEntry> horses;
  final List<RosterEntry> chariots;
  final List<RosterTrack> tracks;
  final List<RosterRaceType> raceTypes;
  final Map<String, Object?> raw;

  /// Chariot parts (H2, ADR-0024): crews assemble their chariot from one
  /// frame, one running gear and one harness.
  final List<RosterComponent> components;

  /// H3 (ADR-0025): every character's values by ID (attributes, skills,
  /// traits, worldview), for the pre-start window to show and edit.
  final Map<String, CharacterValues> values;

  /// The skills and traits characters may have (empty: no list given).
  final List<CatalogEntry> skillList;
  final List<CatalogEntry> traitList;

  /// H4 (ADR-0026): the directed relationships, by (from, to). A pair not
  /// here is 0 0 0.
  final Map<(String, String), Relation> relations;

  /// The relationship of [from] to [to]; 0 0 0 when none is given.
  Relation relationOf(String from, String to) =>
      relations[(from, to)] ?? Relation.none;

  /// The display name of a skill or trait; the ID when unknown.
  String catalogName(String id) {
    for (final e in [...skillList, ...traitList]) {
      if (e.id == id) return e.name;
    }
    return id;
  }

  /// The parts of one kind (`frame`, `running_gear`, `harness`), in roster order.
  List<RosterComponent> componentsOf(String kind) => [
    for (final c in components)
      if (c.kind == kind) c,
  ];

  /// The display name of a driver, horse, chariot or chariot part; the ID
  /// when unknown.
  String nameOf(String id) {
    for (final list in [drivers, horses, chariots]) {
      for (final entry in list) {
        if (entry.id == id) return entry.name;
      }
    }
    for (final c in components) {
      if (c.typeId == id) return c.name;
    }
    return id;
  }
}

/// A directed relationship's three values, −3..+3 each (H4, GDD §11):
/// attachment (JSON `affection`), trust and recognition (JSON `respect`).
final class Relation {
  const Relation({this.affection = 0, this.trust = 0, this.respect = 0});
  final int affection;
  final int trust;
  final int respect;

  static const none = Relation();

  /// The JSON keys, in the order the window shows them.
  static const keys = ['affection', 'trust', 'respect'];

  int operator [](String key) => switch (key) {
    'affection' => affection,
    'trust' => trust,
    'respect' => respect,
    _ => throw ArgumentError.value(key, 'key'),
  };

  Relation withValue(String key, int value) => Relation(
    affection: key == 'affection' ? value : affection,
    trust: key == 'trust' ? value : trust,
    respect: key == 'respect' ? value : respect,
  );

  bool get isNone => affection == 0 && trust == 0 && respect == 0;

  Map<String, Object?> toJson(String from, String to) => {
    'fromId': from,
    'toId': to,
    'affection': affection,
    'trust': trust,
    'respect': respect,
  };

  @override
  bool operator ==(Object other) =>
      other is Relation &&
      other.affection == affection &&
      other.trust == trust &&
      other.respect == respect;

  @override
  int get hashCode => Object.hash(affection, trust, respect);
}

/// An entry of the roster's skill or trait list (H3).
final class CatalogEntry {
  const CatalogEntry(this.id, this.name, this.roles);
  final String id;
  final String name;

  /// `driver`, `horse` or both.
  final List<String> roles;
}

/// The GDD worldview (GDD §7): three axes of three states each; the middle
/// state is the default.
final class Worldview {
  const Worldview({
    this.others = 'selfish',
    this.rules = 'conformist',
    this.emotions = 'balanced',
  });

  /// kind, selfish or evil.
  final String others;

  /// principled, conformist or chaotic.
  final String rules;

  /// passionate, balanced or quiet.
  final String emotions;

  static const othersStates = ['kind', 'selfish', 'evil'];
  static const rulesStates = ['principled', 'conformist', 'chaotic'];
  static const emotionsStates = ['passionate', 'balanced', 'quiet'];

  Worldview copyWith({String? others, String? rules, String? emotions}) =>
      Worldview(
        others: others ?? this.others,
        rules: rules ?? this.rules,
        emotions: emotions ?? this.emotions,
      );

  Map<String, Object?> toJson() => {
    'others': others,
    'rules': rules,
    'emotions': emotions,
  };

  @override
  bool operator ==(Object other) =>
      other is Worldview &&
      other.others == others &&
      other.rules == rules &&
      other.emotions == emotions;

  @override
  int get hashCode => Object.hash(others, rules, emotions);
}

/// A character's values (H3, ADR-0025): the GDD's base characteristics
/// 1..6 (3 average), skills 1..6 (missing: 3), traits and worldview.
final class CharacterValues {
  CharacterValues({
    required this.role,
    Map<String, int>? attributes,
    Map<String, int>? skills,
    List<String>? traits,
    this.worldview = const Worldview(),
  }) : attributes = {
         for (final key in attributeKeys) key: attributes?[key] ?? 3,
       },
       skills = {...?skills},
       traits = [...?traits];

  /// `driver` or `horse`.
  final String role;
  final Map<String, int> attributes;
  final Map<String, int> skills;
  final List<String> traits;
  Worldview worldview;

  /// Mental (GDD §7, in its order), then physical.
  static const mentalKeys = [
    'tenderness',
    'temperament',
    'intelligence',
    'pride',
    'will',
    'charisma',
  ];
  static const physicalKeys = ['strength', 'agility', 'endurance', 'beauty'];
  static const attributeKeys = [...mentalKeys, ...physicalKeys];

  CharacterValues copy() => CharacterValues(
    role: role,
    attributes: attributes,
    skills: skills,
    traits: traits,
    worldview: worldview,
  );

  bool sameAs(CharacterValues other) =>
      _sameMap(attributes, other.attributes) &&
      _sameMap(skills, other.skills) &&
      traits.length == other.traits.length &&
      traits.toSet().containsAll(other.traits) &&
      worldview == other.worldview;

  static bool _sameMap(Map<String, int> a, Map<String, int> b) =>
      a.length == b.length && a.entries.every((e) => b[e.key] == e.value);

  /// The setup's values for one race (race-setup `characters`).
  Map<String, Object?> toJson(String characterId) => {
    'characterId': characterId,
    'attributes': attributes,
    'skills': skills,
    'traits': traits,
    'worldview': worldview.toJson(),
  };
}

/// A chariot part of the roster: its kind, name and parameters (public, H2).
final class RosterComponent {
  const RosterComponent(this.typeId, this.kind, this.name, this.parameters);
  final String typeId;

  /// `frame`, `running_gear` or `harness`.
  final String kind;
  final String name;
  final Map<String, double> parameters;
}

final class RosterEntry {
  const RosterEntry(this.id, this.name);
  final String id;
  final String name;
}

final class RosterTrack {
  const RosterTrack(
    this.trackId,
    this.name,
    this.laps,
    this.laneCount, {
    this.sections = const [],
  });
  final String trackId;
  final String name;
  final int laps;
  final int laneCount;

  /// The track's sections as the host sent them (race-roster track
  /// sections); the pre-start window copies them to edit a track (H1).
  final List<Map<String, Object?>> sections;
}

final class RosterRaceType {
  const RosterRaceType(
    this.raceTypeId,
    this.name,
    this.category, {
    this.laps,
    this.maxCrews,
  });
  final String raceTypeId;
  final String name;

  /// Horses per chariot: 1, 2 or 4.
  final int category;
  final int? laps;
  final int? maxCrews;
}

/// The kind of a decoded line: a session message ("session.*") or not.
bool isSessionKind(Object? kind) =>
    kind is String && kind.startsWith('session.');

/// Parses a decoded session line. Throws [SessionProtocolException].
SessionMessage parseSessionMessage(Map<String, Object?> object) {
  final kind = object['kind'];
  switch (kind) {
    case 'session.hello':
      if (object['protocol'] != 'race-session') {
        throw const SessionProtocolException(
          'hello: protocol is not race-session',
        );
      }
      final version = _int(object, 'schemaVersion');
      if (version != 1) {
        throw SessionProtocolException(
          'hello: unsupported schemaVersion $version',
        );
      }
      final view = _string(object, 'rosterView');
      if (view != 'public' && view != 'full') {
        throw SessionProtocolException('hello: unknown rosterView $view');
      }
      return SessionHello(
        schemaVersion: version,
        stepTicks: _int(object, 'stepTicks'),
        roster: parseRosterSummary(_map(object, 'roster')),
        fullRoster: view == 'full',
      );
    case 'session.started':
      return SessionStarted(
        raceId: _string(object, 'raceId'),
        tickDurationUs: _int(object, 'tickDurationUs'),
        playerCrews: _strings(object, 'playerCrews'),
      );
    case 'session.decision':
      return SessionDecision(
        tick: _int(object, 'tick'),
        crewId: _string(object, 'crewId'),
        options: [
          for (final option in _list(object, 'options'))
            if (option is Map<String, Object?>)
              DecisionOption(
                actionId: _string(option, 'actionId'),
                available: _bool(option, 'available'),
                failed: _optString(option, 'failed'),
                utility: _optNum(option, 'utility'),
              )
            else
              throw const SessionProtocolException(
                'decision: option is not an object',
              ),
        ],
      );
    case 'session.paused':
      final reason = _string(object, 'reason');
      final value = PauseReason.values.where((r) => r.name == reason);
      if (value.isEmpty) {
        throw SessionProtocolException('paused: unknown reason $reason');
      }
      return SessionPaused(_int(object, 'tick'), value.first);
    case 'session.accepted':
      return SessionAccepted(_string(object, 'cmd'));
    case 'session.rejected':
      return SessionRejected(
        _string(object, 'cmd'),
        _string(object, 'reason'),
        object.containsKey('issues') ? _strings(object, 'issues') : const [],
      );
    case 'session.outcome':
      return SessionOutcome(_map(object, 'outcome'));
    default:
      throw SessionProtocolException('unknown session message $kind');
  }
}

RosterSummary parseRosterSummary(Map<String, Object?> roster) {
  List<RosterEntry> entries(String key, String idKey) => [
    for (final item in _list(roster, key))
      if (item is Map<String, Object?>)
        RosterEntry(
          _string(item, idKey),
          _optString(item, 'name') ?? _string(item, idKey),
        )
      else
        throw SessionProtocolException('roster: $key holds a non-object'),
  ];
  return RosterSummary(
    rosterId: _string(roster, 'rosterId'),
    drivers: entries('drivers', 'characterId'),
    horses: entries('horses', 'characterId'),
    chariots: roster.containsKey('chariots')
        ? entries('chariots', 'chariotId')
        : const [],
    values: {
      for (final (key, role) in [('drivers', 'driver'), ('horses', 'horse')])
        for (final item in _list(roster, key))
          if (item is Map<String, Object?> &&
              const [
                'attributes',
                'skills',
                'traits',
                'worldview',
              ].any(item.containsKey))
            _string(item, 'characterId'): _values(item, role),
    },
    skillList: _catalog(roster, 'skills', 'skillId'),
    relations: {
      if (roster.containsKey('relationships'))
        for (final item in _list(roster, 'relationships'))
          (_string(_object(item), 'fromId'), _string(_object(item), 'toId')):
              _relation(_object(item)),
    },
    traitList: _catalog(roster, 'traits', 'traitId'),
    components: [
      if (roster.containsKey('componentTypes'))
        for (final item in _list(roster, 'componentTypes'))
          if (item is Map<String, Object?>)
            _component(item)
          else
            throw const SessionProtocolException(
              'roster: componentTypes holds a non-object',
            ),
    ],
    tracks: [
      for (final item in _list(roster, 'tracks'))
        if (item is Map<String, Object?>)
          RosterTrack(
            _string(item, 'trackId'),
            _optString(item, 'name') ?? _string(item, 'trackId'),
            _int(item, 'laps'),
            _int(item, 'laneCount'),
            sections: [
              for (final section
                  in item.containsKey('sections')
                      ? _list(item, 'sections')
                      : const <Object?>[])
                if (section is Map<String, Object?>)
                  section
                else
                  throw const SessionProtocolException(
                    'roster: a track section is not an object',
                  ),
            ],
          )
        else
          throw const SessionProtocolException(
            'roster: tracks holds a non-object',
          ),
    ],
    raceTypes: [
      for (final item in _list(roster, 'raceTypes'))
        if (item is Map<String, Object?>)
          RosterRaceType(
            _string(item, 'raceTypeId'),
            _optString(item, 'name') ?? _string(item, 'raceTypeId'),
            _int(item, 'category'),
            laps: item.containsKey('laps') ? _int(item, 'laps') : null,
            maxCrews: item.containsKey('maxCrews')
                ? _int(item, 'maxCrews')
                : null,
          )
        else
          throw const SessionProtocolException(
            'roster: raceTypes holds a non-object',
          ),
    ],
    raw: roster,
  );
}

String? _optString(Map<String, Object?> o, String key) =>
    o.containsKey(key) ? _string(o, key) : null;

double? _optNum(Map<String, Object?> o, String key) {
  if (!o.containsKey(key)) return null;
  final value = o[key];
  if (value is num && value.isFinite) return value.toDouble();
  throw SessionProtocolException('$key: expected a number');
}

String _string(Map<String, Object?> o, String key) {
  final value = o[key];
  if (value is String) return value;
  throw SessionProtocolException('$key: expected a string');
}

int _int(Map<String, Object?> o, String key) {
  final value = o[key];
  if (value is int) return value;
  if (value is double && value.isFinite && value == value.truncateToDouble()) {
    return value.toInt();
  }
  throw SessionProtocolException('$key: expected an integer');
}

bool _bool(Map<String, Object?> o, String key) {
  final value = o[key];
  if (value is bool) return value;
  throw SessionProtocolException('$key: expected true or false');
}

List<Object?> _list(Map<String, Object?> o, String key) {
  final value = o[key];
  if (value is List<Object?>) return value;
  throw SessionProtocolException('$key: expected an array');
}

Map<String, Object?> _map(Map<String, Object?> o, String key) {
  final value = o[key];
  if (value is Map<String, Object?>) return value;
  throw SessionProtocolException('$key: expected an object');
}

List<String> _strings(Map<String, Object?> o, String key) => [
  for (final item in _list(o, key))
    if (item is String)
      item
    else
      throw SessionProtocolException('$key: expected strings'),
];

const _componentKinds = {'frame', 'running_gear', 'harness'};

RosterComponent _component(Map<String, Object?> item) {
  final kind = _string(item, 'kind');
  if (!_componentKinds.contains(kind)) {
    throw SessionProtocolException('roster: unknown component kind $kind');
  }
  final parameters = <String, double>{};
  if (item.containsKey('parameters')) {
    final p = item['parameters'];
    if (p is! Map<String, Object?>) {
      throw const SessionProtocolException(
        'roster: component parameters must be an object',
      );
    }
    for (final e in p.entries) {
      final v = e.value;
      if (v is! num || !v.isFinite) {
        throw SessionProtocolException(
          'roster: component parameter ${e.key} must be a number',
        );
      }
      parameters[e.key] = v.toDouble();
    }
  }
  return RosterComponent(
    _string(item, 'typeId'),
    kind,
    _optString(item, 'name') ?? _string(item, 'typeId'),
    parameters,
  );
}

CharacterValues _values(Map<String, Object?> item, String role) {
  Map<String, int> ints(String key) {
    if (!item.containsKey(key)) return const {};
    final map = item[key];
    if (map is! Map<String, Object?>) {
      throw SessionProtocolException('roster: $key must be an object');
    }
    if (key == 'attributes') {
      for (final k in map.keys) {
        if (!CharacterValues.attributeKeys.contains(k)) {
          throw SessionProtocolException('roster: unknown attribute $k');
        }
      }
    }
    return {
      for (final e in map.entries)
        e.key: switch (e.value) {
          final int v when v >= 1 && v <= 6 => v,
          _ => throw SessionProtocolException(
            'roster: $key.${e.key} must be a whole number 1..6',
          ),
        },
    };
  }

  var worldview = const Worldview();
  if (item.containsKey('worldview') &&
      item['worldview'] is! Map<String, Object?>) {
    throw SessionProtocolException('roster: worldview must be an object');
  }
  if (item['worldview'] case final Map<String, Object?> w) {
    for (final k in w.keys) {
      if (!const ['others', 'rules', 'emotions'].contains(k)) {
        throw SessionProtocolException('roster: unknown worldview axis $k');
      }
    }
    String axis(String key, List<String> states, String or) {
      final value = w[key] ?? or;
      if (value is String && states.contains(value)) return value;
      throw SessionProtocolException(
        'roster: worldview.$key is not one of $states',
      );
    }

    worldview = Worldview(
      others: axis('others', Worldview.othersStates, 'selfish'),
      rules: axis('rules', Worldview.rulesStates, 'conformist'),
      emotions: axis('emotions', Worldview.emotionsStates, 'balanced'),
    );
  }
  return CharacterValues(
    role: role,
    attributes: ints('attributes'),
    skills: ints('skills'),
    traits: item.containsKey('traits') ? _strings(item, 'traits') : const [],
    worldview: worldview,
  );
}

Map<String, Object?> _object(Object? item) => item is Map<String, Object?>
    ? item
    : throw SessionProtocolException(
        'roster: relationships holds a non-object',
      );

Relation _relation(Map<String, Object?> item) {
  for (final k in item.keys) {
    if (!const ['fromId', 'toId', ...Relation.keys].contains(k)) {
      throw SessionProtocolException('roster: unknown relationship field $k');
    }
  }
  int value(String key) => switch (item[key]) {
    null => 0,
    final int v when v >= -3 && v <= 3 => v,
    _ => throw SessionProtocolException(
      'roster: relationship $key must be a whole number -3..3',
    ),
  };
  return Relation(
    affection: value('affection'),
    trust: value('trust'),
    respect: value('respect'),
  );
}

List<CatalogEntry> _catalog(
  Map<String, Object?> roster,
  String key,
  String idKey,
) => [
  if (roster.containsKey(key))
    for (final item in _list(roster, key))
      if (item is Map<String, Object?>)
        CatalogEntry(
          _string(item, idKey),
          _optString(item, 'name') ?? _string(item, idKey),
          switch (_strings(item, 'roles')) {
            final roles
                when roles.isNotEmpty &&
                    roles.every(const ['driver', 'horse'].contains) =>
              roles,
            _ => throw SessionProtocolException(
              'roster: $key roles are driver or horse',
            ),
          },
        )
      else
        throw SessionProtocolException('roster: $key holds a non-object'),
];
