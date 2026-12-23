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
    this.problem,
  });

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

  void _change(void Function() change) => setState(change);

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
    return ListView(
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
                onSelected: (_) =>
                    _change(() => _choice.setRaceType(type.raceTypeId)),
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
                    '${track.laneCount} дорожки · ${track.laps} кр. по умолчанию',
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
                child: const Text('как у трассы'),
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
        const SizedBox(height: 16),
        if (widget.problem case final problem?)
          Padding(
            padding: const EdgeInsets.only(bottom: 8),
            child: Text(
              problem,
              style: TextStyle(color: theme.colorScheme.error),
            ),
          ),
        for (final problem in problems)
          Padding(
            padding: const EdgeInsets.only(bottom: 4),
            child: Text(
              problem,
              style: TextStyle(color: theme.colorScheme.error),
            ),
          ),
        if (problems.isEmpty && _choice.crews.every((c) => !c.player))
          const Padding(
            padding: EdgeInsets.only(bottom: 4),
            child: Text(
              'Вы ни одним экипажем не правите: заезд можно только смотреть.',
            ),
          ),
        const SizedBox(height: 8),
        FilledButton.icon(
          key: const Key('prestart-start'),
          onPressed: problems.isEmpty
              ? () => widget.onStart(_choice.copy())
              : null,
          icon: const Icon(Icons.flag),
          label: const Text('Старт'),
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
          const SizedBox(height: 8),
          for (var i = 0; i < _choice.crews.length; i++) _crew(theme, i),
        ],
      ),
    );
  }

  Widget _crew(ThemeData theme, int index) {
    final crew = _choice.crews[index];
    final usedDrivers = {for (final c in _choice.crews) c.driverId};
    final usedHorses = {for (final c in _choice.crews) ...c.horseIds};
    final usedChariots = {for (final c in _choice.crews) c.chariotId};

    // The current one and the free ones: nobody can be picked twice.
    Widget pick(
      String label,
      Key key,
      String value,
      List<RosterEntry> entries,
      Set<String> used,
      void Function(String) onChanged,
    ) => SizedBox(
      width: 190,
      // A controlled DropdownButton: the choice may change under it (a new
      // race type adds horses).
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
            items: [
              for (final entry in entries)
                if (entry.id == value || !used.contains(entry.id))
                  DropdownMenuItem(
                    value: entry.id,
                    child: Text(entry.name, overflow: TextOverflow.ellipsis),
                  ),
            ],
            onChanged: (id) {
              if (id != null) _change(() => onChanged(id));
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
                    crew.driverId,
                    _roster.drivers,
                    usedDrivers,
                    (id) => crew.driverId = id,
                  ),
                  for (var h = 0; h < crew.horseIds.length; h++)
                    pick(
                      'Лошадь ${h + 1}',
                      Key('crew-$index-horse-$h'),
                      crew.horseIds[h],
                      _roster.horses,
                      usedHorses,
                      (id) => crew.horseIds = [...crew.horseIds]..[h] = id,
                    ),
                  pick(
                    'Колесница',
                    Key('crew-$index-chariot'),
                    crew.chariotId,
                    _roster.chariots,
                    usedChariots,
                    (id) => crew.chariotId = id,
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
      ),
    );
  }
}
