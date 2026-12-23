import 'package:race_presentation_protocol/race_session.dart';

/// A race setup chosen from the roster without asking (stage G4, until the
/// pre-start window of G5 lets the player choose): the race type with two
/// horses if there is one, else the first; the first track; as many crews as
/// the race type allows (at most six), each with the next driver, the next
/// horses and the next chariot in roster order; the player drives the first.
///
/// Returns null when the roster cannot fill one crew.
Map<String, Object?>? quickSetup(RosterSummary roster, {int seed = 1}) {
  if (roster.raceTypes.isEmpty || roster.tracks.isEmpty) return null;
  final raceType = roster.raceTypes.firstWhere(
    (r) => r.category == 2,
    orElse: () => roster.raceTypes.first,
  );
  final horsesPerCrew = raceType.category;
  final crews = [
    roster.drivers.length,
    roster.horses.length ~/ horsesPerCrew,
    roster.chariots.length,
    raceType.maxCrews ?? 6,
    6,
  ].reduce((a, b) => a < b ? a : b);
  if (crews < 1) return null;
  final track = roster.tracks.first;
  return {
    'kind': 'race-setup',
    'schemaVersion': 1,
    'raceId': 'race.quick.${raceType.raceTypeId}.${track.trackId}',
    'raceTypeId': raceType.raceTypeId,
    'trackId': track.trackId,
    'seed': seed,
    'crews': [
      for (var i = 0; i < crews; i++)
        {
          // Explicit, so the window knows each crew's ID without the host's
          // naming rule.
          'crewId': _crewId(roster.drivers[i].id, i),
          'driverId': roster.drivers[i].id,
          'horseIds': [
            for (var h = 0; h < horsesPerCrew; h++)
              roster.horses[i * horsesPerCrew + h].id,
          ],
          'chariotId': roster.chariots[i].id,
          if (i == 0) 'controlMode': 'player_driver',
        },
    ],
  };
}

String _crewId(String driverId, int index) {
  final name = driverId.startsWith('driver.')
      ? driverId.substring('driver.'.length)
      : driverId;
  return name.isEmpty ? 'crew.$index' : 'crew.$name';
}
