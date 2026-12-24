import 'package:race_presentation_protocol/race_session.dart';

import 'track_draft.dart';

/// One crew of the race being chosen.
final class CrewChoice {
  CrewChoice({
    required this.driverId,
    required this.horseIds,
    required this.chariotId,
    this.player = false,
  });

  String driverId;
  List<String> horseIds;
  String chariotId;

  /// The player drives this crew (controlMode player_driver).
  bool player;

  CrewChoice copy() => CrewChoice(
    driverId: driverId,
    horseIds: [...horseIds],
    chariotId: chariotId,
    player: player,
  );
}

/// The race the pre-start window (stage G5) builds: race type, track, laps,
/// seed and crews, from the roster the host sent. Pure state: the window
/// draws it and changes it; [toSetup] gives the race-setup document for
/// race-session/1's `start`.
///
/// Rules checked here so the window can say what is wrong before the host
/// does: every crew has a driver, the race type's number of horses and a
/// chariot; nobody and no chariot is in two crews; at least one crew and no
/// more than the race type allows. The host checks everything again.
final class RaceChoice {
  RaceChoice._(this.roster);

  /// Bigas if the roster has them, a random track from [seed] (H1; with
  /// [randomTrack] false the roster's first track, as [quickSetup] uses), as
  /// many crews as the race type allows (at most six) in roster order, the
  /// player driving the first.
  factory RaceChoice.initial(
    RosterSummary roster, {
    int seed = 1,
    bool randomTrack = true,
  }) {
    final choice = RaceChoice._(roster)..seed = seed;
    if (roster.raceTypes.isEmpty) return choice;
    choice.raceTypeId = roster.raceTypes
        .firstWhere(
          (r) => r.category == 2,
          orElse: () => roster.raceTypes.first,
        )
        .raceTypeId;
    if (randomTrack) {
      choice.track = TrackDraft.random(seed);
    } else if (roster.tracks.isNotEmpty) {
      choice.setTrack(roster.tracks.first.trackId);
    }
    final per = choice.horsesPerCrew;
    final count = [
      roster.drivers.length,
      per == 0 ? 0 : roster.horses.length ~/ per,
      roster.chariots.length,
      choice.maxCrews,
      defaultCrews,
    ].reduce((a, b) => a < b ? a : b);
    for (var i = 0; i < count; i++) {
      choice.crews.add(
        CrewChoice(
          driverId: roster.drivers[i].id,
          horseIds: [
            for (var h = 0; h < per; h++) roster.horses[i * per + h].id,
          ],
          chariotId: roster.chariots[i].id,
          player: i == 0,
        ),
      );
    }
    return choice;
  }

  /// Crews of a race chosen without asking.
  static const defaultCrews = 6;

  /// The most crews a race may have when its type sets no limit.
  static const crewLimit = 8;

  final RosterSummary roster;
  String? raceTypeId;

  /// The track being built: a roster track (unchanged or edited) or a random
  /// one (H1, ADR-0023).
  TrackDraft? track;

  /// Laps set in the window; null: the race type's, else the track's.
  int? laps;
  int seed = 1;
  final crews = <CrewChoice>[];

  RosterRaceType? get raceType =>
      roster.raceTypes.where((r) => r.raceTypeId == raceTypeId).firstOrNull;

  int get horsesPerCrew => raceType?.category ?? 0;
  int get maxCrews => raceType?.maxCrews ?? crewLimit;

  /// Laps the race will run.
  int get effectiveLaps => laps ?? raceType?.laps ?? track?.laps ?? 1;

  /// The track's ID in the race.
  String? get trackId => track?.trackId;

  RaceChoice copy() {
    final other = RaceChoice._(roster)
      ..raceTypeId = raceTypeId
      ..track = track?.copy()
      ..laps = laps
      ..seed = seed;
    other.crews.addAll(crews.map((c) => c.copy()));
    return other;
  }

  Set<String> get _usedDrivers => {for (final c in crews) c.driverId};
  Set<String> get _usedHorses => {for (final c in crews) ...c.horseIds};
  Set<String> get _usedChariots => {for (final c in crews) c.chariotId};

  /// A new race type: every crew gets the type's number of horses (keeping
  /// the ones it has, adding free ones), crews past its limit go.
  void setRaceType(String id) {
    if (id == raceTypeId) return;
    raceTypeId = id;
    laps = null;
    // Past the limit: the last crews go, the player's kept as long as any.
    while (crews.length > maxCrews) {
      final other = crews.lastIndexWhere((c) => !c.player);
      crews.removeAt(other >= 0 ? other : crews.length - 1);
    }
    final per = horsesPerCrew;
    for (final crew in crews) {
      if (crew.horseIds.length > per) {
        crew.horseIds = crew.horseIds.sublist(0, per);
      }
    }
    for (final crew in crews) {
      while (crew.horseIds.length < per) {
        final free = _firstFree(roster.horses, _usedHorses);
        if (free == null) break;
        crew.horseIds = [...crew.horseIds, free];
      }
    }
  }

  /// One of the roster's tracks, as it is (it can then be edited).
  void setTrack(String id) {
    final t = roster.tracks.where((t) => t.trackId == id).firstOrNull;
    if (t == null) return;
    track = TrackDraft.fromRoster(
      t.trackId,
      t.name,
      t.laps,
      t.laneCount,
      t.sections,
    );
  }

  /// A new random track.
  void randomTrack(int trackSeed) {
    track = TrackDraft.random(trackSeed, laneCount: track?.laneCount ?? 4);
  }

  /// Adds a crew of free driver, horses and chariot; false when the race is
  /// full or the roster has nobody left.
  bool addCrew() {
    if (!canAddCrew) return false;
    final driver = _firstFree(roster.drivers, _usedDrivers)!;
    final chariot = _firstFree(roster.chariots, _usedChariots)!;
    final horses = <String>[];
    final used = _usedHorses;
    for (final horse in roster.horses) {
      if (horses.length == horsesPerCrew) break;
      if (!used.contains(horse.id)) horses.add(horse.id);
    }
    crews.add(
      CrewChoice(
        driverId: driver,
        horseIds: horses,
        chariotId: chariot,
        player: crews.every((c) => !c.player),
      ),
    );
    return true;
  }

  bool get canAddCrew =>
      raceType != null &&
      crews.length < maxCrews &&
      _firstFree(roster.drivers, _usedDrivers) != null &&
      _firstFree(roster.chariots, _usedChariots) != null &&
      roster.horses.where((h) => !_usedHorses.contains(h.id)).length >=
          horsesPerCrew;

  void removeCrew(int index) {
    crews.removeAt(index);
  }

  /// The player drives crew [index] (one crew at a time; again: nobody, the
  /// player only watches).
  void togglePlayer(int index) {
    final was = crews[index].player;
    for (final crew in crews) {
      crew.player = false;
    }
    crews[index].player = !was;
  }

  static String? _firstFree(List<RosterEntry> list, Set<String> used) {
    for (final entry in list) {
      if (!used.contains(entry.id)) return entry.id;
    }
    return null;
  }

  /// What keeps the race from starting, in words; empty: it can start.
  List<String> problems() {
    final out = <String>[];
    if (raceType == null) out.add('Не выбран тип гонки.');
    if (track case final track?) {
      out.addAll(track.problems());
    } else {
      out.add('Не выбрана трасса.');
    }
    if (crews.isEmpty) out.add('Нет ни одного экипажа.');
    if (crews.length > maxCrews) {
      out.add('В этом типе гонки не больше $maxCrews экипажей.');
    }
    if (laps != null && laps! < 1) {
      out.add('Кругов должно быть не меньше одного.');
    }
    final drivers = <String>{}, horses = <String>{}, chariots = <String>{};
    for (var i = 0; i < crews.length; i++) {
      final crew = crews[i];
      final n = i + 1;
      if (crew.horseIds.length != horsesPerCrew) {
        out.add('Экипаж $n: нужно лошадей — $horsesPerCrew.');
      }
      if (!drivers.add(crew.driverId)) {
        out.add(
          'Экипаж $n: ${roster.nameOf(crew.driverId)} уже правит другим экипажем.',
        );
      }
      for (final horse in crew.horseIds) {
        if (!horses.add(horse)) {
          out.add('Экипаж $n: ${roster.nameOf(horse)} уже в другой упряжке.');
        }
      }
      if (!chariots.add(crew.chariotId)) {
        out.add(
          'Экипаж $n: колесница «${roster.nameOf(crew.chariotId)}» уже занята.',
        );
      }
    }
    return out;
  }

  /// Puts [id] in a crew's place: the driver ([slot] -1), horse [slot] or
  /// the chariot ([slot] -2). Where [id] is used elsewhere in the race, the
  /// two places swap, so a full race can still be rearranged.
  void assign(int crew, int slot, String id) {
    final target = crews[crew];
    final current = slot == driverSlot
        ? target.driverId
        : slot == chariotSlot
        ? target.chariotId
        : target.horseIds[slot];
    if (current == id) return;
    for (final other in crews) {
      if (slot == driverSlot && other.driverId == id) other.driverId = current;
      if (slot == chariotSlot && other.chariotId == id) {
        other.chariotId = current;
      }
      if (slot >= 0) {
        final i = other.horseIds.indexOf(id);
        if (i >= 0) other.horseIds = [...other.horseIds]..[i] = current;
      }
    }
    if (slot == driverSlot) {
      target.driverId = id;
    } else if (slot == chariotSlot) {
      target.chariotId = id;
    } else {
      target.horseIds = [...target.horseIds]..[slot] = id;
    }
  }

  static const driverSlot = -1;
  static const chariotSlot = -2;

  /// Which crew (index) uses [id] in a place of this kind, other than
  /// [except]; null when it is free.
  int? usedBy(String id, int slot, int except) {
    for (var i = 0; i < crews.length; i++) {
      if (i == except) continue;
      final c = crews[i];
      if (slot == driverSlot
          ? c.driverId == id
          : slot == chariotSlot
          ? c.chariotId == id
          : c.horseIds.contains(id)) {
        return i;
      }
    }
    return null;
  }

  /// Moves a crew one place up or down the start order (crews fill the grid
  /// in this order, ADR-0019).
  void move(int crew, int by) {
    final to = crew + by;
    if (to < 0 || to >= crews.length) return;
    final moved = crews.removeAt(crew);
    crews.insert(to, moved);
  }

  /// Crew IDs in order: `crew.` and the driver ID without `driver.`, made
  /// unique where two drivers would give the same one.
  List<String> crewIds() {
    final taken = <String>{};
    return [
      for (var i = 0; i < crews.length; i++)
        () {
          var id = crewIdFor(crews[i].driverId, i);
          if (!taken.add(id)) {
            var n = 2;
            while (!taken.add('$id.$n')) {
              n++;
            }
            id = '$id.$n';
          }
          return id;
        }(),
    ];
  }

  /// The race-setup document (docs/contracts/CONTENT.md, ADR-0019).
  Map<String, Object?> toSetup() => {
    'kind': 'race-setup',
    'schemaVersion': 1,
    'raceId': raceIdFor(raceTypeId ?? '', trackId ?? ''),
    'raceTypeId': raceTypeId,
    // An unchanged roster track goes by its ID, any other with its sections.
    if (track?.presetId case final id?)
      'trackId': id
    else
      'track': track?.toJson(),
    if (laps != null) 'laps': laps,
    'seed': seed,
    'crews': [
      for (final (i, crew) in crews.indexed)
        {
          // Explicit, so the window knows each crew's ID without the host's
          // naming rule.
          'crewId': crewIds()[i],
          'driverId': crew.driverId,
          'horseIds': crew.horseIds,
          'chariotId': crew.chariotId,
          if (crew.player) 'controlMode': 'player_driver',
        },
    ],
  };
}

/// A crew's ID from its driver: `crew.` and the driver ID without `driver.`.
String crewIdFor(String driverId, int index) {
  final name = driverId.startsWith('driver.')
      ? driverId.substring('driver.'.length)
      : driverId;
  return name.isEmpty ? 'crew.$index' : 'crew.$name';
}

/// A race's ID from its type and track: `race.biga.big_oval` for
/// `race.biga` on `track.big_oval`.
String raceIdFor(String raceTypeId, String trackId) {
  String strip(String id, String prefix) =>
      id.startsWith(prefix) ? id.substring(prefix.length) : id;
  return 'race.${strip(raceTypeId, 'race.')}.${strip(trackId, 'track.')}';
}
