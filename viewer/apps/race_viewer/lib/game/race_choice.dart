import 'package:race_presentation_protocol/race_session.dart';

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

  /// Bigas if the roster has them, the first track, as many crews as the
  /// race type allows (at most six) in roster order, the player driving the
  /// first. The same race as [quickSetup] with the same seed.
  factory RaceChoice.initial(RosterSummary roster, {int seed = 1}) {
    final choice = RaceChoice._(roster)..seed = seed;
    if (roster.raceTypes.isEmpty || roster.tracks.isEmpty) return choice;
    choice
      ..raceTypeId = roster.raceTypes
          .firstWhere(
            (r) => r.category == 2,
            orElse: () => roster.raceTypes.first,
          )
          .raceTypeId
      ..trackId = roster.tracks.first.trackId;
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
  String? trackId;

  /// Laps set in the window; null: the race type's, else the track's.
  int? laps;
  int seed = 1;
  final crews = <CrewChoice>[];

  RosterRaceType? get raceType =>
      roster.raceTypes.where((r) => r.raceTypeId == raceTypeId).firstOrNull;
  RosterTrack? get track =>
      roster.tracks.where((t) => t.trackId == trackId).firstOrNull;

  int get horsesPerCrew => raceType?.category ?? 0;
  int get maxCrews => raceType?.maxCrews ?? crewLimit;

  /// Laps the race will run.
  int get effectiveLaps => laps ?? raceType?.laps ?? track?.laps ?? 1;

  RaceChoice copy() {
    final other = RaceChoice._(roster)
      ..raceTypeId = raceTypeId
      ..trackId = trackId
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
    raceTypeId = id;
    laps = null;
    while (crews.length > maxCrews) {
      crews.removeLast();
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

  void setTrack(String id) {
    trackId = id;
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
    if (track == null) out.add('Не выбрана трасса.');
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

  /// Whether [id] is used by more than one place of the race (to mark it).
  bool isRepeated(String id) {
    var count = 0;
    for (final crew in crews) {
      if (crew.driverId == id) count++;
      if (crew.chariotId == id) count++;
      count += crew.horseIds.where((h) => h == id).length;
    }
    return count > 1;
  }

  /// The race-setup document (docs/contracts/CONTENT.md, ADR-0019).
  Map<String, Object?> toSetup() => {
    'kind': 'race-setup',
    'schemaVersion': 1,
    'raceId': raceIdFor(raceTypeId ?? '', trackId ?? ''),
    'raceTypeId': raceTypeId,
    'trackId': trackId,
    if (laps != null) 'laps': laps,
    'seed': seed,
    'crews': [
      for (final crew in crews)
        {
          // Explicit, so the window knows each crew's ID without the host's
          // naming rule.
          'crewId': crewIdFor(crew.driverId, crews.indexOf(crew)),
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
