import 'package:race_presentation_protocol/race_session.dart';

import 'race_choice.dart';

/// A race setup chosen from the roster without asking: [RaceChoice.initial]
/// with the roster's first track (bigas if there are any, up to six crews, the player
/// driving the first). Tests and `--game --quick` use it; the player
/// normally chooses in the pre-start window (G5).
///
/// Returns null when the roster cannot fill one crew.
Map<String, Object?>? quickSetup(RosterSummary roster, {int seed = 1}) {
  final choice = RaceChoice.initial(roster, seed: seed, randomTrack: false);
  if (choice.crews.isEmpty || choice.problems().isNotEmpty) return null;
  return choice.toSetup();
}
