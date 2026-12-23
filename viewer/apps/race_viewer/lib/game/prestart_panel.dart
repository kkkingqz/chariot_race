import 'dart:math' as math;

import 'package:material_ui/material_ui.dart';
import 'package:race_presentation_protocol/race_session.dart';

import 'race_choice.dart';

/// The pre-start window (stage G5, owner 2026-12-22: "before the start, a
/// window to choose who takes part and the race type"). Everything comes from
/// the roster the host sent: race type (1, 2 or 4 horses), track, laps, seed,
/// and each crew's driver, horses and chariot; the player picks the crew they
/// drive (or none, to watch). Start sends the race-setup to the host.
class PreStartPanel extends StatefulWidget {
  const PreStartPanel({
    super.key,
    required this.initial,
    required this.onStart,
    this.onChanged,
    this.problem,
    this.blocked,
  });

  /// Every edit, so the game window can keep the draft when the panel goes.
  final void Function(RaceChoice choice)? onChanged;

  /// Why nothing can start now (the host is busy or gone); Start is off.
  final String? blocked;

  /// The choice to begin with: the last race's, or [RaceChoice.initial].
  final RaceChoice initial;
  final void Function(RaceChoice choice) onStart;

  /// Why the host refused the last start, if it did.
  final String? problem;

  @override
  State<PreStartPanel> createState() => _PreStartPanelState();
}

class _PreStartPanelState extends State<PreStartPanel> {
  late final RaceChoice _choice = widget.initial.copy();
  final _random = math.Random();

  RosterSummary get _roster => _choice.roster;

  /// Set by the first edit: the host's last refusal is about another choice.
  bool _edited = false;

  void _change(void Function() change) {
    setState(() {
      change();
      _edited = true;
    });
    widget.onChanged?.call(_choice.copy());
  }

  static String _lanes(int n) {
    final tens = n % 100;
    final ones = n % 10;
    if (tens >= 11 && tens <= 14) return '$n дорожек';
    if (ones == 1) return '$n дорожка';
    if (ones >= 2 && ones <= 4) return '$n дорожки';
    return '$n дорожек';
  }

  String _horsesText(int category) => switch (category) {
    1 => 'одна лошадь',
    2 => 'две лошади',
    4 => 'четыре лошади',
    _ => '$category лошади',
  };

  @override
  Widget build(BuildContext context) {
    final theme = Theme.of(context);
    final problems = _choice.problems();
    return Row(
      key: const Key('prestart'),
      crossAxisAlignment: CrossAxisAlignment.stretch,
      children: [
        SizedBox(width: 340, child: _race(theme, problems)),
        const VerticalDivider(width: 1),
        Expanded(child: _crews(theme)),
      ],
    );
  }

  /// Left: race type, track, laps, seed, what is wrong, Start.
  Widget _race(ThemeData theme, List<String> problems) {
    final title = theme.textTheme.titleSmall;
    final choices = ListView(
      padding: const EdgeInsets.all(16),
      children: [
        Text('Тип гонки', style: title),
        const SizedBox(height: 6),
        Wrap(
          spacing: 6,
          runSpacing: 6,
          children: [
            for (final type in _roster.raceTypes)
              ChoiceChip(
                key: Key('race-type-${type.raceTypeId}'),
                label: Text(type.name),
                tooltip: _horsesText(type.category),
                selected: _choice.raceTypeId == type.raceTypeId,
                onSelected: (on) {
                  if (on) _change(() => _choice.setRaceType(type.raceTypeId));
                },
              ),
          ],
        ),
        const SizedBox(height: 16),
        Text('Трасса', style: title),
        const SizedBox(height: 4),
        RadioGroup<String>(
          groupValue: _choice.trackId,
          onChanged: (id) {
            if (id != null) _change(() => _choice.setTrack(id));
          },
          child: Column(
            children: [
              for (final track in _roster.tracks)
                RadioListTile<String>(
                  key: Key('track-${track.trackId}'),
                  value: track.trackId,
                  dense: true,
                  contentPadding: EdgeInsets.zero,
                  title: Text(track.name),
                  subtitle: Text(
                    '${_lanes(track.laneCount)} · ${track.laps} кр. по умолчанию',
                  ),
                ),
            ],
          ),
        ),
        const SizedBox(height: 12),
        Text('Круги', style: title),
        Row(
          children: [
            IconButton(
              key: const Key('laps-minus'),
              tooltip: 'Меньше кругов',
              onPressed: _choice.effectiveLaps > 1
                  ? () =>
                        _change(() => _choice.laps = _choice.effectiveLaps - 1)
                  : null,
              icon: const Icon(Icons.remove),
            ),
            Text(
              '${_choice.effectiveLaps}',
              key: const Key('laps'),
              style: theme.textTheme.titleMedium,
            ),
            IconButton(
              key: const Key('laps-plus'),
              tooltip: 'Больше кругов',
              onPressed: _choice.effectiveLaps < 20
                  ? () =>
                        _change(() => _choice.laps = _choice.effectiveLaps + 1)
                  : null,
              icon: const Icon(Icons.add),
            ),
            if (_choice.laps != null)
              TextButton(
                onPressed: () => _change(() => _choice.laps = null),
                child: const Text('по умолчанию'),
              ),
          ],
        ),
        const SizedBox(height: 8),
        Text('Случай', style: title),
        Row(
          children: [
            Text('сид ${_choice.seed}', key: const Key('seed')),
            IconButton(
              key: const Key('seed-new'),
              tooltip: 'Другой случай: другие броски в заезде',
              onPressed: () =>
                  _change(() => _choice.seed = _random.nextInt(1000000)),
              icon: const Icon(Icons.casino_outlined),
            ),
          ],
        ),
      ],
    );
    // What keeps the race from starting and Start stay in view below the
    // choices.
    final error = TextStyle(color: theme.colorScheme.error);
    final notes = <Widget>[
      if (widget.blocked case final blocked?) Text(blocked, style: error),
      if (!_edited)
        if (widget.problem case final problem?) Text(problem, style: error),
      for (final problem in problems) Text(problem, style: error),
      if (problems.isEmpty && _choice.crews.every((c) => !c.player))
        const Text(
          'Вы ни одним экипажем не правите: заезд можно только смотреть.',
        ),
    ];
    return Column(
      crossAxisAlignment: CrossAxisAlignment.stretch,
      children: [
        Expanded(child: choices),
        const Divider(height: 1),
        Padding(
          padding: const EdgeInsets.all(16),
          child: Column(
            crossAxisAlignment: CrossAxisAlignment.stretch,
            children: [
              ConstrainedBox(
                constraints: const BoxConstraints(maxHeight: 120),
                child: SingleChildScrollView(
                  child: Column(
                    crossAxisAlignment: CrossAxisAlignment.start,
                    children: [
                      for (final note in notes)
                        Padding(
                          padding: const EdgeInsets.only(bottom: 4),
                          child: note,
                        ),
                    ],
                  ),
                ),
              ),
              const SizedBox(height: 4),
              FilledButton.icon(
                key: const Key('prestart-start'),
                onPressed: problems.isEmpty && widget.blocked == null
                    ? () => widget.onStart(_choice.copy())
                    : null,
                icon: const Icon(Icons.flag),
                label: const Text('Старт'),
              ),
            ],
          ),
        ),
      ],
    );
  }

  /// Right: the crews, one card each, and adding one.
  Widget _crews(ThemeData theme) {
    // At most a few crews: built whole, not lazily.
    return SingleChildScrollView(
      padding: const EdgeInsets.all(16),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.stretch,
        children: [
          Row(
            children: [
              Text(
                'Экипажи: ${_choice.crews.length} из ${_choice.maxCrews}',
                style: theme.textTheme.titleSmall,
              ),
              const Spacer(),
              OutlinedButton.icon(
                key: const Key('crew-add'),
                onPressed: _choice.canAddCrew
                    ? () => _change(() => _choice.addCrew())
                    : null,
                icon: const Icon(Icons.add),
                label: const Text('Добавить экипаж'),
              ),
            ],
          ),
          Text(
            'Порядок экипажей — порядок на старте: дорожки изнутри наружу, потом следующий ряд.',
            style: theme.textTheme.bodySmall,
          ),
          const SizedBox(height: 8),
          for (var i = 0; i < _choice.crews.length; i++) _crew(theme, i),
        ],
      ),
    );
  }

  Widget _crew(ThemeData theme, int index) {
    final crew = _choice.crews[index];

    // Every entry; one used by another crew says which, and picking it swaps
    // the two places, so a full race can still be rearranged.
    Widget pick(
      String label,
      Key key,
      int slot,
      String value,
      List<RosterEntry> entries,
    ) => SizedBox(
      width: 190,
      // A controlled DropdownButton: the choice may change under it (a
      // new race type adds horses, a swap moves an entry away).
      child: InputDecorator(
        decoration: InputDecoration(
          labelText: label,
          isDense: true,
          border: const OutlineInputBorder(),
          contentPadding: const EdgeInsets.fromLTRB(10, 6, 4, 6),
        ),
        child: DropdownButtonHideUnderline(
          child: DropdownButton<String>(
            key: key,
            value: value,
            isExpanded: true,
            isDense: true,
            selectedItemBuilder: (context) => [
              for (final entry in entries)
                Text(entry.name, overflow: TextOverflow.ellipsis),
            ],
            items: [
              for (final entry in entries)
                DropdownMenuItem(
                  value: entry.id,
                  child: Text(switch (_choice.usedBy(entry.id, slot, index)) {
                    final other? => '${entry.name} ↔ экипаж ${other + 1}',
                    null => entry.name,
                  }, overflow: TextOverflow.ellipsis),
                ),
            ],
            onChanged: (id) {
              if (id != null) _change(() => _choice.assign(index, slot, id));
            },
          ),
        ),
      ),
    );

    return Card(
      key: Key('crew-$index'),
      color: crew.player
          ? theme.colorScheme.primaryContainer.withValues(alpha: 0.6)
          : null,
      margin: const EdgeInsets.only(bottom: 8),
      child: Padding(
        padding: const EdgeInsets.all(10),
        child: Row(
          crossAxisAlignment: CrossAxisAlignment.start,
          children: [
            SizedBox(
              width: 28,
              child: Padding(
                padding: const EdgeInsets.only(top: 10),
                child: Text('${index + 1}', style: theme.textTheme.titleMedium),
              ),
            ),
            Expanded(
              child: Wrap(
                spacing: 8,
                runSpacing: 8,
                children: [
                  pick(
                    'Возница',
                    Key('crew-$index-driver'),
                    RaceChoice.driverSlot,
                    crew.driverId,
                    _roster.drivers,
                  ),
                  for (var h = 0; h < crew.horseIds.length; h++)
                    pick(
                      'Лошадь ${h + 1}',
                      Key('crew-$index-horse-$h'),
                      h,
                      crew.horseIds[h],
                      _roster.horses,
                    ),
                  pick(
                    'Колесница',
                    Key('crew-$index-chariot'),
                    RaceChoice.chariotSlot,
                    crew.chariotId,
                    _roster.chariots,
                  ),
                ],
              ),
            ),
            Column(
              children: [
                FilterChip(
                  key: Key('crew-$index-player'),
                  label: const Text('Правлю я'),
                  selected: crew.player,
                  onSelected: (_) => _change(() => _choice.togglePlayer(index)),
                ),
                Row(
                  mainAxisSize: MainAxisSize.min,
                  children: [
                    IconButton(
                      key: Key('crew-$index-up'),
                      tooltip: 'Выше на старте',
                      onPressed: index > 0
                          ? () => _change(() => _choice.move(index, -1))
                          : null,
                      icon: const Icon(Icons.arrow_upward),
                    ),
                    IconButton(
                      key: Key('crew-$index-down'),
                      tooltip: 'Ниже на старте',
                      onPressed: index + 1 < _choice.crews.length
                          ? () => _change(() => _choice.move(index, 1))
                          : null,
                      icon: const Icon(Icons.arrow_downward),
                    ),
                    IconButton(
                      key: Key('crew-$index-remove'),
                      tooltip: 'Убрать экипаж',
                      onPressed: () => _change(() => _choice.removeCrew(index)),
                      icon: const Icon(Icons.delete_outline),
                    ),
                  ],
                ),
              ],
            ),
          ],
        ),
      ),
    );
  }
}
