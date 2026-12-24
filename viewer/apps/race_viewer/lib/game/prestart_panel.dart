import 'dart:math' as math;

import 'package:material_ui/material_ui.dart';
import 'package:race_presentation_protocol/race_presentation_protocol.dart'
    show SectionKind;
import 'package:race_presentation_protocol/race_session.dart';

import 'package:race_vector_prepare/race_vector_prepare.dart';

import 'characters_panel.dart';
import 'race_choice.dart';
import 'section_legend.dart';
import 'track_draft.dart';
import 'track_preview.dart';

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
    required this.content,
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

  /// Theme and glyphs for the track picture.
  final VectorContent content;

  @override
  State<PreStartPanel> createState() => _PreStartPanelState();
}

class _PreStartPanelState extends State<PreStartPanel> {
  late final RaceChoice _choice = widget.initial.copy();
  final _random = math.Random();

  RosterSummary get _roster => _choice.roster;

  /// Set by the first edit: the host's last refusal is about another choice.
  bool _edited = false;

  /// The right side's tab: crews, the track's sections (H1) or the
  /// characters (H3).
  int _tab = 0;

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
        Expanded(
          child: Column(
            crossAxisAlignment: CrossAxisAlignment.stretch,
            children: [
              Padding(
                padding: const EdgeInsets.fromLTRB(16, 12, 16, 0),
                child: Align(
                  alignment: Alignment.centerLeft,
                  child: SegmentedButton<int>(
                    key: const Key('prestart-tabs'),
                    segments: const [
                      ButtonSegment(
                        value: 0,
                        label: Text('Экипажи'),
                        icon: Icon(Icons.groups_outlined),
                      ),
                      ButtonSegment(
                        value: 1,
                        label: Text('Трасса'),
                        icon: Icon(Icons.route_outlined),
                      ),
                      ButtonSegment(
                        value: 2,
                        label: Text('Персонажи'),
                        icon: Icon(Icons.psychology_outlined),
                      ),
                    ],
                    selected: {_tab},
                    onSelectionChanged: (v) => setState(() => _tab = v.first),
                  ),
                ),
              ),
              Expanded(
                child: switch (_tab) {
                  1 => _trackEditor(theme),
                  2 => CharactersPanel(choice: _choice, change: _change),
                  _ => _crews(theme),
                },
              ),
            ],
          ),
        ),
      ],
    );
  }

  /// Left: race type, track, laps, seed, what is wrong, Start.
  Widget _race(ThemeData theme, List<String> problems) {
    final title = theme.textTheme.titleSmall;
    // A few rows: built whole (not lazily), so every one can be scrolled to.
    final choices = SingleChildScrollView(
      padding: const EdgeInsets.all(16),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.stretch,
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
            groupValue: _choice.track?.presetId ?? _ownTrack,
            onChanged: (id) {
              if (id == null) return;
              if (id == _randomTrack) {
                _change(() => _choice.randomTrack(_random.nextInt(1000000)));
              } else if (id != _ownTrack) {
                _change(() => _choice.setTrack(id));
              }
            },
            child: Column(
              children: [
                RadioListTile<String>(
                  key: const Key('track-random'),
                  value: _randomTrack,
                  dense: true,
                  contentPadding: EdgeInsets.zero,
                  title: const Text('Новая случайная'),
                  subtitle: const Text(
                    'прямые в начале и в конце, два поворота',
                  ),
                ),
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
                if (_choice.track case final track? when track.presetId == null)
                  RadioListTile<String>(
                    key: const Key('track-own'),
                    value: _ownTrack,
                    dense: true,
                    contentPadding: EdgeInsets.zero,
                    title: Text(track.name),
                    subtitle: Text(_trackSummary(track)),
                  ),
              ],
            ),
          ),
          Align(
            alignment: Alignment.centerLeft,
            child: TextButton.icon(
              key: const Key('track-edit'),
              onPressed: () => setState(() => _tab = 1),
              icon: const Icon(Icons.edit_road_outlined),
              label: const Text('Участки трассы'),
            ),
          ),
          Align(
            alignment: Alignment.centerLeft,
            child: TextButton.icon(
              key: const Key('characters-edit'),
              onPressed: () => setState(() => _tab = 2),
              icon: const Icon(Icons.psychology_outlined),
              label: Text(
                _choice.racingEdits == 0
                    ? 'Персонажи: навыки и характер'
                    : 'Персонажи: изменено ${_choice.racingEdits}',
              ),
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
                    ? () => _change(
                        () => _choice.laps = _choice.effectiveLaps - 1,
                      )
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
                    ? () => _change(
                        () => _choice.laps = _choice.effectiveLaps + 1,
                      )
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
      ),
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

  static const _randomTrack = '\u0000random';
  static const _ownTrack = '\u0000own';

  String _trackSummary(TrackDraft track) =>
      '${_lanes(track.laneCount)} · ${track.sections.length} уч. · круг ${track.lapLength.round()} м';

  /// The type's name, the same as in the legend.
  static String kindName(DraftKind kind) =>
      SectionColors.name(sectionKind(kind));

  /// The race's section kind of a section being built (same names).
  static SectionKind sectionKind(DraftKind kind) => switch (kind) {
    DraftKind.straight => SectionKind.straight,
    DraftKind.turn => SectionKind.turn,
    DraftKind.rough => SectionKind.rough,
    DraftKind.obstacle => SectionKind.obstacle,
    DraftKind.narrow => SectionKind.narrow,
  };

  static IconData kindIcon(DraftKind kind) => switch (kind) {
    DraftKind.straight => Icons.straight,
    DraftKind.turn => Icons.u_turn_left,
    DraftKind.rough => Icons.grain,
    DraftKind.obstacle => Icons.warning_amber_rounded,
    DraftKind.narrow => Icons.compress,
  };

  /// Right, «Трасса»: the picture, lanes and the sections one row each.
  Widget _trackEditor(ThemeData theme) {
    final track = _choice.track;
    if (track == null) {
      return const Center(child: Text('В составе нет трасс.'));
    }
    return Column(
      crossAxisAlignment: CrossAxisAlignment.stretch,
      children: [
        // About a third of the height: the sections stay in view on a
        // small window.
        SizedBox(
          height: (MediaQuery.sizeOf(context).height * 0.28).clamp(100, 220),
          child: Padding(
            padding: const EdgeInsets.fromLTRB(16, 8, 16, 0),
            child: TrackPreview(track: track, content: widget.content),
          ),
        ),
        Padding(
          padding: const EdgeInsets.fromLTRB(16, 6, 16, 0),
          child: SectionLegend(
            kinds: track.sections.map((s) => sectionKind(s.kind)),
            theme: widget.content.theme,
          ),
        ),
        Padding(
          padding: const EdgeInsets.fromLTRB(16, 4, 16, 4),
          child: Wrap(
            crossAxisAlignment: WrapCrossAlignment.center,
            spacing: 12,
            children: [
              Text(track.name, style: theme.textTheme.titleSmall),
              Text('круг ${track.lapLength.round()} м'),
              Row(
                mainAxisSize: MainAxisSize.min,
                children: [
                  IconButton(
                    key: const Key('lanes-minus'),
                    tooltip: 'Меньше дорожек',
                    onPressed: track.laneCount > TrackDraft.minLanes
                        ? () => _change(
                            () => track.setLaneCount(track.laneCount - 1),
                          )
                        : null,
                    icon: const Icon(Icons.remove),
                  ),
                  Text(_lanes(track.laneCount), key: const Key('lanes')),
                  IconButton(
                    key: const Key('lanes-plus'),
                    tooltip: 'Больше дорожек',
                    onPressed: track.laneCount < TrackDraft.maxLanes
                        ? () => _change(
                            () => track.setLaneCount(track.laneCount + 1),
                          )
                        : null,
                    icon: const Icon(Icons.add),
                  ),
                ],
              ),
              if (track.sidesUneven)
                Text(
                  'Стороны: ${track.homeLength.round()} и ${track.backLength.round()} м, '
                  'на карте трасса чуть растянется',
                  style: theme.textTheme.bodySmall,
                ),
            ],
          ),
        ),
        const Divider(height: 1),
        Expanded(
          child: SingleChildScrollView(
            padding: const EdgeInsets.all(16),
            child: Column(
              crossAxisAlignment: CrossAxisAlignment.stretch,
              children: [
                Text(
                  'Финиш между последним и первым участком. Первый и последний — '
                  'прямые, поворотов два, по полкруга.',
                  style: theme.textTheme.bodySmall,
                ),
                const SizedBox(height: 8),
                for (var i = 0; i < track.sections.length; i++)
                  _section(theme, track, i),
              ],
            ),
          ),
        ),
      ],
    );
  }

  Widget _section(ThemeData theme, TrackDraft track, int index) {
    final section = track.sections[index];
    final fixed = track.isFixed(index);
    Widget stepper(
      String key,
      String text,
      bool canDown,
      bool canUp,
      void Function(int by) step,
    ) => Row(
      mainAxisSize: MainAxisSize.min,
      children: [
        IconButton(
          key: Key('section-$index-$key-minus'),
          visualDensity: VisualDensity.compact,
          onPressed: canDown ? () => _change(() => step(-1)) : null,
          icon: const Icon(Icons.remove),
        ),
        Flexible(child: Text(text, key: Key('section-$index-$key'))),
        IconButton(
          key: Key('section-$index-$key-plus'),
          visualDensity: VisualDensity.compact,
          onPressed: canUp ? () => _change(() => step(1)) : null,
          icon: const Icon(Icons.add),
        ),
      ],
    );
    void changed() {
      section.touch();
      track.edited();
    }

    final details = <Widget>[
      if (section.kind == DraftKind.turn)
        stepper(
          'radius',
          'радиус ${section.radiusMeters.round()} м · ${section.length.round()} м',
          section.radiusMeters > 15,
          section.radiusMeters < 60,
          (by) {
            section.radiusMeters += 5 * by;
            changed();
          },
        )
      else
        stepper(
          'length',
          '${section.lengthMeters.round()} м',
          section.lengthMeters > TrackDraft.minLength,
          section.lengthMeters < TrackDraft.maxLength,
          (by) {
            section.lengthMeters += 10 * by;
            changed();
          },
        ),
      if (section.kind == DraftKind.rough)
        SizedBox(
          width: 220,
          child: Row(
            children: [
              const Text('неровность'),
              Expanded(
                child: Slider(
                  key: Key('section-$index-roughness'),
                  value: section.roughness.clamp(0.1, 1.0),
                  min: 0.1,
                  max: 1,
                  divisions: 9,
                  label: section.roughness.toStringAsFixed(1),
                  onChanged: (v) => _change(() {
                    section.roughness = v;
                    changed();
                  }),
                ),
              ),
            ],
          ),
        ),
      if (section.kind == DraftKind.narrow)
        stepper(
          'open',
          'открыто ${_lanes(section.openLanes)}',
          section.openLanes > 1,
          section.openLanes < track.laneCount - 1,
          (by) {
            section.openLanes += by;
            changed();
          },
        ),
      if (section.kind == DraftKind.obstacle)
        Wrap(
          spacing: 4,
          crossAxisAlignment: WrapCrossAlignment.center,
          children: [
            const Text('на дорожках'),
            for (var lane = 0; lane < track.laneCount; lane++)
              FilterChip(
                key: Key('section-$index-lane-$lane'),
                label: Text('${lane + 1}'),
                visualDensity: VisualDensity.compact,
                selected: section.obstacleLanes.contains(lane),
                onSelected: (on) => _change(() {
                  final lanes = {...section.obstacleLanes};
                  on ? lanes.add(lane) : lanes.remove(lane);
                  // At least one lane: the last one stays.
                  if (lanes.isNotEmpty) section.obstacleLanes = lanes;
                  changed();
                }),
              ),
          ],
        ),
    ];
    return Card(
      key: Key('section-$index'),
      margin: const EdgeInsets.only(bottom: 6),
      child: Padding(
        padding: const EdgeInsets.symmetric(horizontal: 10, vertical: 4),
        child: Row(
          children: [
            SizedBox(
              width: 26,
              child: Text('${index + 1}', style: theme.textTheme.titleSmall),
            ),
            SectionSwatch(
              key: Key('section-$index-swatch'),
              kind: sectionKind(section.kind),
              theme: widget.content.theme,
              size: 26,
              child: Icon(kindIcon(section.kind), size: 18),
            ),
            const SizedBox(width: 6),
            SizedBox(
              width: 172,
              child: fixed
                  ? Text(
                      kindName(section.kind),
                      style: theme.textTheme.bodyLarge,
                    )
                  : DropdownButton<DraftKind>(
                      key: Key('section-$index-kind'),
                      value: section.kind,
                      isDense: true,
                      isExpanded: true,
                      underline: const SizedBox.shrink(),
                      items: [
                        for (final kind in DraftKind.values)
                          if (kind != DraftKind.turn)
                            DropdownMenuItem(
                              value: kind,
                              child: Text(kindName(kind)),
                            ),
                      ],
                      onChanged: (kind) {
                        if (kind != null) {
                          _change(() => track.setKind(index, kind));
                        }
                      },
                    ),
            ),
            Expanded(
              child: Wrap(
                spacing: 12,
                runSpacing: 2,
                crossAxisAlignment: WrapCrossAlignment.center,
                children: details,
              ),
            ),
            if (index < track.sections.length - 1)
              PopupMenuButton<DraftKind>(
                key: Key('section-$index-insert'),
                tooltip: 'Добавить участок после этого',
                icon: const Icon(Icons.add_road),
                onSelected: (kind) =>
                    _change(() => track.insertAfter(index, kind)),
                itemBuilder: (context) => [
                  for (final kind in DraftKind.values)
                    if (kind != DraftKind.turn)
                      PopupMenuItem(value: kind, child: Text(kindName(kind))),
                ],
              )
            else
              const SizedBox(width: 48),
            IconButton(
              key: Key('section-$index-remove'),
              tooltip: 'Убрать участок',
              onPressed: fixed
                  ? null
                  : () => _change(() => track.remove(index)),
              icon: const Icon(Icons.delete_outline),
            ),
          ],
        ),
      ),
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

    // A chariot part: every part of the kind (parts may serve several crews),
    // each with what it does in the list.
    Widget part(String label, Key key, String kind, String value) {
      final parts = _roster.componentsOf(kind);
      return SizedBox(
        width: 190,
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
              value: parts.any((c) => c.typeId == value) ? value : null,
              isExpanded: true,
              isDense: true,
              itemHeight: null,
              menuWidth: 300,
              selectedItemBuilder: (context) => [
                for (final c in parts)
                  Text(partShortName(c), overflow: TextOverflow.ellipsis),
              ],
              items: [
                for (final c in parts)
                  DropdownMenuItem(
                    value: c.typeId,
                    child: Padding(
                      padding: const EdgeInsets.symmetric(vertical: 4),
                      child: Column(
                        crossAxisAlignment: CrossAxisAlignment.start,
                        mainAxisSize: MainAxisSize.min,
                        children: [
                          Text(c.name),
                          Text(
                            partDetails(c),
                            style: theme.textTheme.bodySmall,
                          ),
                        ],
                      ),
                    ),
                  ),
              ],
              onChanged: (id) {
                if (id != null) _change(() => _choice.setPart(index, kind, id));
              },
            ),
          ),
        ),
      );
    }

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
                  part(
                    'Каркас',
                    Key('crew-$index-frame'),
                    RaceChoice.kindFrame,
                    crew.frameId,
                  ),
                  part(
                    'Ходовая',
                    Key('crew-$index-gear'),
                    RaceChoice.kindGear,
                    crew.gearId,
                  ),
                  part(
                    'Сбруя',
                    Key('crew-$index-harness'),
                    RaceChoice.kindHarness,
                    crew.harnessId,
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

/// What a chariot part does, in a few words, from its parameters (stub
/// values until formula tuning, ADR-0012): durability, handling, mass,
/// rolling drag, control, transfer.
String partDetails(RosterComponent part) {
  // Up to three decimals, trailing zeros dropped: 0.025, 1.1, 130.
  String num(double v) => v
      .toStringAsFixed(3)
      .replaceFirst(RegExp(r'0+$'), '')
      .replaceFirst(RegExp(r'\.$'), '');
  final p = part.parameters;
  return [
    if (p['massKg'] case final v?) '${num(v)} кг',
    if (p['handling'] case final v?) 'управляемость ${num(v)}',
    if (p['control'] case final v?) 'контроль ${num(v)}',
    if (p['transfer'] case final v?) 'тяга ${num(v)}',
    if (p['rollingDrag'] case final v?) 'сопротивление ${num(v)}',
    if (p['durability'] case final v?) 'прочность ${num(v)}',
  ].join(' · ');
}

/// A part's name without its kind, for the field that already says the kind:
/// «Гоночная» in the field «Ходовая».
String partShortName(RosterComponent part) {
  final short = part.name
      .replaceFirst(
        RegExp(r'\s+(каркас|ходовая|сбруя)$', caseSensitive: false),
        '',
      )
      .trim();
  return short.isEmpty ? part.name : short;
}
