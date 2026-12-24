import 'package:material_ui/material_ui.dart';
import 'package:race_presentation_protocol/race_presentation_protocol.dart';
import 'package:race_presentation_protocol/race_session.dart';

import 'game_texts.dart';

/// Names and facts of a race that the panels share: who drives which crew,
/// which crews the player drives, where the sections are.
final class RaceNames {
  RaceNames(
    this.begin,
    this.roster,
    this.playerCrews, {
    this.chariots = const {},
    this.parts = const {},
    this.values,
    this.relation,
  }) : _crews = {for (final c in begin.crews) c.crewId: c},
       _sections = {for (final s in begin.track.sections) s.sectionId: s};

  final PresentationBegin begin;
  final RosterSummary? roster;
  final List<String> playerCrews;

  /// Chariot ID (or, for a chariot of parts, its name) by crew ID, from the
  /// setup the window sent.
  final Map<String, String> chariots;

  /// H6: a chariot of parts' frame, running gear and harness type IDs, by
  /// crew ID, from the setup the window sent.
  final Map<String, (String, String, String)> parts;

  /// H6: a character's values in this race (the roster's, or the
  /// pre-start window's changes), and a relationship in this race.
  final CharacterValues? Function(String characterId)? values;
  final Relation Function(String from, String to)? relation;

  /// The crew's driver and horse IDs.
  String? driverId(String crewId) => _crews[crewId]?.driverId;
  List<String> horseIds(String crewId) => _crews[crewId]?.horseIds ?? const [];

  /// A driver's, horse's or part's name.
  String nameOf(String id) => _name(id);
  final Map<String, CrewBegin> _crews;
  final Map<String, TrackSection> _sections;

  String _name(String id) => roster?.nameOf(id) ?? id;

  /// The crew's name: its driver's.
  String crew(String crewId) {
    final crew = _crews[crewId];
    return crew == null ? crewId : _name(crew.driverId);
  }

  List<String> horses(String crewId) => [
    for (final h in _crews[crewId]?.horseIds ?? const <String>[]) _name(h),
  ];

  String? chariot(String crewId) {
    final id = chariots[crewId];
    return id == null ? null : _name(id);
  }

  bool isPlayer(String crewId) => playerCrews.contains(crewId);

  /// Crews in the order they crossed the finish line so far.
  List<String> finishOrder = const [];

  /// Race order on screen: the final places once the race gives them; until
  /// then finished crews in finish order, racing crews by distance, then the
  /// crews out of the race. The core gives places only at the end, so the
  /// window works out the running order itself.
  List<CrewPresentation> ordered(PresentationSnapshot snapshot) {
    int group(CrewPresentation c) => c.place != null
        ? 0
        : c.state == CrewState.finished
        ? 1
        : c.state == CrewState.racing
        ? 2
        : 3;
    int finished(CrewPresentation c) {
      final i = finishOrder.indexOf(c.crewId);
      return i < 0 ? finishOrder.length : i;
    }

    return [...snapshot.crews]..sort((a, b) {
      final g = group(a).compareTo(group(b));
      if (g != 0) return g;
      return switch (group(a)) {
        0 => a.place!.compareTo(b.place!),
        1 => finished(a).compareTo(finished(b)),
        _ => b.progressMeters.compareTo(a.progressMeters),
      };
    });
  }

  /// The crew's place now: its final place, or its position in [ordered]
  /// while it is racing or has finished; null once it is out of the race.
  int? positionOf(PresentationSnapshot snapshot, String crewId) {
    final crews = ordered(snapshot);
    final i = crews.indexWhere((c) => c.crewId == crewId);
    if (i < 0) return null;
    final crew = crews[i];
    if (crew.place != null) return crew.place;
    return crew.state == CrewState.racing || crew.state == CrewState.finished
        ? i + 1
        : null;
  }

  String section(String sectionId) {
    final section = _sections[sectionId];
    return section == null ? sectionId : GameTexts.section(section.kind);
  }

  int get laps => begin.track.laps;
}

IconData _badgeIcon(String badge) => switch (badge) {
  'contact' => Icons.flash_on,
  'refused' => Icons.block,
  'injury' => Icons.healing,
  'exhausted' => Icons.battery_alert,
  'component_damage' => Icons.build,
  _ => Icons.info_outline,
};

IconData? _stateIcon(CrewState state) => switch (state) {
  CrewState.racing => null,
  CrewState.finished => Icons.flag,
  CrewState.dnf => Icons.cancel,
  CrewState.withdrawn => Icons.exit_to_app,
  CrewState.incapacitated => Icons.personal_injury,
};

/// State icons of a crew: its state when not racing, then its badges.
class CrewIcons extends StatelessWidget {
  const CrewIcons(this.crew, {super.key, this.size = 16});
  final CrewPresentation crew;
  final double size;

  @override
  Widget build(BuildContext context) {
    final color = Theme.of(context).colorScheme.onSurfaceVariant;
    final state = _stateIcon(crew.state);
    return Row(
      mainAxisSize: MainAxisSize.min,
      children: [
        if (state != null)
          Tooltip(
            message: GameTexts.state(crew.state),
            child: Icon(state, size: size, color: color),
          ),
        for (final badge in crew.badges)
          Tooltip(
            message: GameTexts.badge(badge),
            child: Icon(_badgeIcon(badge), size: size, color: color),
          ),
      ],
    );
  }
}

/// Top left: every crew in race order with place, lap, section, gap to the
/// leader, speed and state icons. Hidden values never show here.
class ParticipantsPanel extends StatelessWidget {
  const ParticipantsPanel({
    super.key,
    required this.snapshot,
    required this.names,
    this.onOpen,
    this.open,
  });

  final PresentationSnapshot snapshot;
  final RaceNames names;

  /// H6: a press on a crew opens its card; [open] is the crew shown.
  final void Function(String crewId)? onOpen;
  final String? open;

  @override
  Widget build(BuildContext context) {
    final theme = Theme.of(context);
    final crews = names.ordered(snapshot);
    // The gap counts among the crews still racing; the others show their state.
    final racing = crews.where(
      (c) => c.state == CrewState.racing && c.place == null,
    );
    final leader = racing.isEmpty ? null : racing.first;
    final small = theme.textTheme.bodySmall!.copyWith(
      fontFeatures: const [FontFeature.tabularFigures()],
    );
    return Column(
      key: const Key('participants'),
      crossAxisAlignment: CrossAxisAlignment.stretch,
      children: [
        Padding(
          padding: const EdgeInsets.fromLTRB(12, 10, 12, 6),
          child: Text('Участники', style: theme.textTheme.titleSmall),
        ),
        Expanded(
          child: ListView.separated(
            itemCount: crews.length,
            separatorBuilder: (_, _) => const Divider(height: 1),
            itemBuilder: (context, i) {
              final crew = crews[i];
              final player = names.isPlayer(crew.crewId);
              final stillRacing =
                  crew.state == CrewState.racing && crew.place == null;
              final progress = !stillRacing || leader == null
                  ? GameTexts.state(crew.state)
                  : identical(crew, leader)
                  ? 'лидер · ${(crew.speedMps * 3.6).toStringAsFixed(0)} км/ч'
                  : '+${(leader.progressMeters - crew.progressMeters).toStringAsFixed(0)} м · '
                        '${(crew.speedMps * 3.6).toStringAsFixed(0)} км/ч';
              final lap = crew.lap.clamp(1, names.laps);
              return Semantics(
                button: onOpen != null,
                selected: crew.crewId == open,
                child: Material(
                  color: crew.crewId == open
                      ? theme.colorScheme.secondaryContainer
                      : player
                      ? theme.colorScheme.primaryContainer.withValues(
                          alpha: 0.6,
                        )
                      : Colors.transparent,
                  child: InkWell(
                    key: Key('participant-${crew.crewId}'),
                    onTap: onOpen == null ? null : () => onOpen!(crew.crewId),
                    child: Padding(
                      padding: const EdgeInsets.symmetric(
                        horizontal: 12,
                        vertical: 6,
                      ),
                      child: Row(
                        crossAxisAlignment: CrossAxisAlignment.start,
                        children: [
                          SizedBox(
                            width: 26,
                            child: Text(
                              names
                                      .positionOf(snapshot, crew.crewId)
                                      ?.toString() ??
                                  '–',
                              style: theme.textTheme.titleMedium,
                            ),
                          ),
                          Expanded(
                            child: Column(
                              crossAxisAlignment: CrossAxisAlignment.start,
                              children: [
                                Row(
                                  children: [
                                    Flexible(
                                      child: Text(
                                        names.crew(crew.crewId) +
                                            (player ? ' (вы)' : ''),
                                        overflow: TextOverflow.ellipsis,
                                        style: player
                                            ? theme.textTheme.bodyMedium!
                                                  .copyWith(
                                                    fontWeight: FontWeight.w600,
                                                  )
                                            : theme.textTheme.bodyMedium,
                                      ),
                                    ),
                                    const SizedBox(width: 4),
                                    CrewIcons(crew, size: 14),
                                  ],
                                ),
                                Text(
                                  'круг $lap/${names.laps} · ${names.section(crew.sectionId)}',
                                  style: small,
                                ),
                                Text(progress, style: small),
                              ],
                            ),
                          ),
                        ],
                      ),
                    ),
                  ),
                ),
              );
            },
          ),
        ),
      ],
    );
  }
}

/// Top right: the player's own chariot — names, position, and its hidden
/// values (player scope: only the player's crews carry them).
class OwnCrewPanel extends StatelessWidget {
  const OwnCrewPanel({
    super.key,
    required this.snapshot,
    required this.names,
    required this.crewId,
  });

  final PresentationSnapshot snapshot;
  final RaceNames names;
  final String? crewId;

  @override
  Widget build(BuildContext context) {
    final theme = Theme.of(context);
    final id = crewId;
    final crew = id == null
        ? null
        : snapshot.crews.where((c) => c.crewId == id).firstOrNull;
    if (id == null || crew == null) {
      return const Center(
        key: Key('own-crew'),
        child: Padding(
          padding: EdgeInsets.all(16),
          child: Text('В этом заезде у вас нет колесницы.'),
        ),
      );
    }
    final debug = crew.debug;
    final small = theme.textTheme.bodySmall!;
    final lane = crew.lane;
    final target = crew.targetLane;
    Widget fact(String label, String value) => Padding(
      padding: const EdgeInsets.symmetric(vertical: 1),
      child: Row(
        children: [
          SizedBox(width: 92, child: Text(label, style: small)),
          Expanded(child: Text(value, style: theme.textTheme.bodyMedium)),
        ],
      ),
    );
    // Shares 0..1 (stamina, condition); race states 0..100 (fear, will to win).
    // highIsBad: fear is a danger when high, the rest when low.
    Widget meter(
      String label,
      String key, {
      double scale = 1,
      bool highIsBad = false,
    }) {
      final value = debug?[key];
      final share = value is num
          ? (value.toDouble() / scale).clamp(0.0, 1.0)
          : null;
      return Padding(
        padding: const EdgeInsets.symmetric(vertical: 2),
        child: Row(
          children: [
            SizedBox(
              width: 92,
              child: Text(label, style: small, overflow: TextOverflow.ellipsis),
            ),
            Expanded(
              child: share == null
                  ? Text('скрыто', style: small)
                  : LinearProgressIndicator(
                      value: share,
                      minHeight: 6,
                      color: (highIsBad ? share > 0.7 : share < 0.3)
                          ? theme.colorScheme.error
                          : null,
                    ),
            ),
            SizedBox(
              width: 40,
              child: Text(
                share == null ? '' : '${(share * 100).round()}%',
                textAlign: TextAlign.right,
                style: small,
              ),
            ),
          ],
        ),
      );
    }

    final horses = names.horses(id);
    final chariot = names.chariot(id);
    final action = debug?['action'];
    final signal = debug?['signal'];
    // A Column, not a lazy list: the panel is short and always built whole.
    return SingleChildScrollView(
      key: const Key('own-crew'),
      padding: const EdgeInsets.fromLTRB(12, 10, 12, 12),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          Text('Ваша колесница', style: theme.textTheme.titleSmall),
          const SizedBox(height: 6),
          Text(names.crew(id), style: theme.textTheme.titleMedium),
          Text([?chariot, ...horses].join(' · '), style: small),
          const SizedBox(height: 8),
          fact('Место', names.positionOf(snapshot, id)?.toString() ?? '–'),
          fact('Круг', '${crew.lap.clamp(1, names.laps)} из ${names.laps}'),
          fact('Участок', names.section(crew.sectionId)),
          fact(
            'Дорожка',
            lane == null
                ? '–'
                : target == null
                ? '${lane + 1}'
                : '${lane + 1} → ${target + 1}',
          ),
          fact('Скорость', '${(crew.speedMps * 3.6).toStringAsFixed(0)} км/ч'),
          fact('Состояние', GameTexts.state(crew.state)),
          if (action is String) fact('Действие', GameTexts.action(action)),
          if (signal is String && signal != 'none')
            fact('Сигнал', _signalText(signal)),
          if (crew.badges.isNotEmpty)
            Padding(
              padding: const EdgeInsets.only(top: 4),
              child: Wrap(
                spacing: 6,
                children: [
                  for (final b in crew.badges)
                    Chip(
                      label: Text(GameTexts.badge(b)),
                      visualDensity: VisualDensity.compact,
                    ),
                ],
              ),
            ),
          const Divider(height: 20),
          Text('Силы', style: small.copyWith(fontWeight: FontWeight.w600)),
          meter(names.crew(id), 'driver.stamina'),
          for (var i = 0; i < horses.length; i++)
            meter(horses[i], 'horse${i + 1}.stamina'),
          const SizedBox(height: 8),
          Text(
            'Снаряжение',
            style: small.copyWith(fontWeight: FontWeight.w600),
          ),
          meter('Каркас', 'frameCondition'),
          meter('Ходовая', 'runningGearCondition'),
          meter('Сбруя', 'harnessCondition'),
          const SizedBox(height: 8),
          Text('Возница', style: small.copyWith(fontWeight: FontWeight.w600)),
          meter('Страх', 'driver.fear', scale: 100, highIsBad: true),
          meter('Воля к победе', 'driver.willToWin', scale: 100),
        ],
      ),
    );
  }

  static String _signalText(String signal) {
    for (final s in OwnerSignal.values) {
      if (s.name == signal) return GameTexts.signal(s);
    }
    return signal;
  }
}
