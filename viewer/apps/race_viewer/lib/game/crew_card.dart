import 'package:material_ui/material_ui.dart';
import 'package:race_presentation_protocol/race_presentation_protocol.dart';
import 'package:race_presentation_protocol/race_session.dart';

import 'characters_panel.dart';
import 'crew_panels.dart';
import 'game_texts.dart';
import 'prestart_panel.dart' show partDetails;

/// Decision (H6, ADR-0028), a named stub with the rule the owner gave (game
/// UI spec, 2026-12-22: "hidden psychology stays hidden"; 2026-12-24: the
/// card shows a crew's *known* characteristics): what the player knows about
/// a crew in its card. Public for every crew: names, the chariot's parts and
/// what they do (equipment is public, ADR-0024) and the race state (place,
/// lap, section, lane, speed, state, marks). Only for the player's own
/// crews: forces, fear and will to win, the parts' condition (the race view
/// carries them only there, ADR-0021), and the characters' values and the
/// relationships inside the crew. Whether rivals' characters may be known
/// before or during a race (the pre-start window shows them, ADR-0025) is the
/// owner's open question; this is the one place to change for it.
abstract final class CrewKnowledge {
  /// Forces, fear and will to win, and the parts' condition. The race view
  /// carries them for every crew in `--scope debug`; the card still shows
  /// them for the player's crews only.
  static bool knowsCondition({required bool own}) => own;

  /// The characters' values (worldview, characteristics, skills, traits)
  /// and the relationships inside the crew.
  static bool knowsCharacters({required bool own}) => own;
}

/// H6: the card of one crew over the map, opened from the participants list
/// and closed with «Закрыть» (or Esc). It follows the race: the values are
/// the snapshot's on screen.
class CrewCard extends StatelessWidget {
  const CrewCard({
    super.key,
    required this.snapshot,
    required this.names,
    required this.crewId,
    required this.onClose,
  });

  final PresentationSnapshot snapshot;
  final RaceNames names;
  final String crewId;
  final VoidCallback onClose;

  @override
  Widget build(BuildContext context) {
    final theme = Theme.of(context);
    final crew = snapshot.crews.where((c) => c.crewId == crewId).firstOrNull;
    final own = names.isPlayer(crewId);
    final small = theme.textTheme.bodySmall!;
    final heading = small.copyWith(fontWeight: FontWeight.w600);
    final knowsCondition = CrewKnowledge.knowsCondition(own: own);
    final knowsCharacters = CrewKnowledge.knowsCharacters(own: own);
    // Hidden values only where the player may know them, whatever the race
    // view carries.
    final debug = knowsCondition ? crew?.debug : null;

    Widget fact(String label, String value, {Key? key}) => Padding(
      padding: const EdgeInsets.symmetric(vertical: 1),
      child: Row(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          SizedBox(width: 104, child: Text(label, style: small)),
          Expanded(
            child: Text(value, key: key, style: theme.textTheme.bodyMedium),
          ),
        ],
      ),
    );
    // A hidden value of this crew as a share 0..1, or null when the race
    // view does not carry it (rivals).
    String? share(String key, {double scale = 1}) {
      final v = debug?[key];
      return v is num
          ? '${((v.toDouble() / scale).clamp(0.0, 1.0) * 100).round()}%'
          : null;
    }

    final roster = names.roster;
    final parts = names.parts[crewId];
    final chariot = names.chariot(crewId);
    final driver = names.driverId(crewId);
    final horses = names.horseIds(crewId);

    Widget character(String id, String role, {String? stamina}) {
      final values = knowsCharacters ? names.values?.call(id) : null;
      return Padding(
        key: Key('crew-card-character-$id'),
        padding: const EdgeInsets.only(top: 4),
        child: Column(
          crossAxisAlignment: CrossAxisAlignment.start,
          children: [
            Text(
              '${names.nameOf(id)} · $role',
              style: theme.textTheme.titleSmall,
            ),
            if (stamina != null) fact('Силы', stamina),
            if (values != null) ...[
              fact(
                'Мировоззрение',
                [
                  CharactersPanel.othersNames[values.worldview.others],
                  CharactersPanel.rulesNames[values.worldview.rules],
                  CharactersPanel.emotionsNames[values.worldview.emotions],
                ].whereType<String>().join(' · '),
              ),
              fact(
                'Ментальные',
                [
                  for (final k in CharacterValues.mentalKeys)
                    '${CharactersPanel.attributeNames[k]} ${values.attributes[k]}',
                ].join(', '),
              ),
              fact(
                'Физические',
                [
                  for (final k in CharacterValues.physicalKeys)
                    '${CharactersPanel.attributeNames[k]} ${values.attributes[k]}',
                ].join(', '),
              ),
              if (values.skills.isNotEmpty)
                fact(
                  'Навыки',
                  [
                    for (final e in values.skills.entries)
                      '${roster?.catalogName(e.key) ?? e.key} ${e.value}',
                  ].join(', '),
                ),
              if (values.traits.isNotEmpty)
                fact(
                  'Черты',
                  [for (final t in values.traits) roster?.catalogName(t) ?? t]
                      .join(', '),
                ),
            ],
          ],
        ),
      );
    }

    String relationText(Relation r) {
      String v(int x) => x > 0 ? '+$x' : (x < 0 ? '−${-x}' : '0');
      return 'привязанность ${v(r.affection)}, доверие ${v(r.trust)}, '
          'признание ${v(r.respect)}';
    }

    final members = [?driver, ...horses];
    final relation = names.relation;
    final relations = knowsCharacters && relation != null
        ? [
            for (final a in members)
              for (final b in members)
                if (a != b && !relation(a, b).isNone) (a, b, relation(a, b)),
          ]
        : const <(String, String, Relation)>[];

    return Card(
      key: const Key('crew-card'),
      elevation: 6,
      margin: EdgeInsets.zero,
      child: Column(
        mainAxisSize: MainAxisSize.min,
        crossAxisAlignment: CrossAxisAlignment.stretch,
        children: [
          Padding(
            padding: const EdgeInsets.fromLTRB(14, 8, 6, 0),
            child: Row(
              children: [
                Expanded(
                  child: Text(
                    names.crew(crewId) + (own ? ' (вы)' : ''),
                    style: theme.textTheme.titleMedium,
                    overflow: TextOverflow.ellipsis,
                  ),
                ),
                TextButton.icon(
                  key: const Key('crew-card-close'),
                  onPressed: onClose,
                  icon: const Icon(Icons.close),
                  label: const Text('Закрыть'),
                ),
              ],
            ),
          ),
          Flexible(
            child: SingleChildScrollView(
              padding: const EdgeInsets.fromLTRB(14, 0, 14, 12),
              child: Column(
                crossAxisAlignment: CrossAxisAlignment.start,
                children: [
                  if (crew != null) ...[
                    Text('В заезде', style: heading),
                    fact(
                      'Место',
                      names.positionOf(snapshot, crewId)?.toString() ?? '–',
                    ),
                    fact(
                      'Круг',
                      '${crew.lap.clamp(1, names.laps)} из ${names.laps}',
                    ),
                    fact('Участок', names.section(crew.sectionId)),
                    fact(
                      'Дорожка',
                      crew.lane == null
                          ? '–'
                          : crew.targetLane == null
                          ? '${crew.lane! + 1}'
                          : '${crew.lane! + 1} → ${crew.targetLane! + 1}',
                    ),
                    fact(
                      'Скорость',
                      '${(crew.speedMps * 3.6).toStringAsFixed(0)} км/ч',
                    ),
                    fact('Состояние', GameTexts.state(crew.state)),
                    if (crew.badges.isNotEmpty)
                      fact(
                        'Отметки',
                        crew.badges.map(GameTexts.badge).join(', '),
                      ),
                    if (share('driver.fear', scale: 100) case final v?)
                      fact('Страх', v),
                    if (share('driver.willToWin', scale: 100) case final v?)
                      fact('Воля к победе', v),
                    const SizedBox(height: 8),
                  ],
                  Text('Колесница', style: heading),
                  if (parts != null && roster != null)
                    for (final (id, condition) in [
                      (parts.$1, 'frameCondition'),
                      (parts.$2, 'runningGearCondition'),
                      (parts.$3, 'harnessCondition'),
                    ])
                      if (roster.components
                              .where((c) => c.typeId == id)
                              .firstOrNull
                          case final part?)
                        fact(
                          part.name,
                          [
                            partDetails(part),
                            if (share(condition) case final v?) 'состояние $v',
                          ].join(' · '),
                          key: Key('crew-card-part-$id'),
                        )
                      else
                        fact(
                          'Неизвестная деталь',
                          [
                            id,
                            if (share(condition) case final v?) 'состояние $v',
                          ].join(' · '),
                        )
                  else ...[
                    // A ready chariot (no parts in the setup): its name, and
                    // the condition of its parts where known.
                    Text(chariot ?? '–', style: theme.textTheme.bodyMedium),
                    for (final (label, condition) in [
                      ('Каркас', 'frameCondition'),
                      ('Ходовая', 'runningGearCondition'),
                      ('Сбруя', 'harnessCondition'),
                    ])
                      if (share(condition) case final v?)
                        fact(label, 'состояние $v'),
                  ],
                  const SizedBox(height: 8),
                  Text('Возница и лошади', style: heading),
                  if (driver != null)
                    character(
                      driver,
                      'возница',
                      stamina: share('driver.stamina'),
                    ),
                  for (var i = 0; i < horses.length; i++)
                    character(
                      horses[i],
                      'лошадь',
                      stamina: share('horse${i + 1}.stamina'),
                    ),
                  if (relations.isNotEmpty) ...[
                    const SizedBox(height: 8),
                    Text('Отношения в экипаже', style: heading),
                    for (final (a, b, r) in relations)
                      fact(
                        '${names.nameOf(a)} → ${names.nameOf(b)}',
                        relationText(r),
                      ),
                  ],
                  if (_hiddenNote(knowsCondition, knowsCharacters)
                      case final note?) ...[
                    const SizedBox(height: 8),
                    Text(
                      note,
                      key: const Key('crew-card-hidden'),
                      style: small,
                    ),
                  ],
                ],
              ),
            ),
          ),
        ],
      ),
    );
  }

  /// What the card leaves out for this crew, in one line; null when nothing.
  static String? _hiddenNote(bool condition, bool characters) =>
      switch ((condition, characters)) {
        (true, true) => null,
        (false, false) =>
          'Силы, состояние снаряжения и характер соперников скрыты.',
        (false, true) => 'Силы и состояние снаряжения соперников скрыты.',
        (true, false) => 'Характер соперников скрыт.',
      };
}
