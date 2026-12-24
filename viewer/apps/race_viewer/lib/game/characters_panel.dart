import 'package:material_ui/material_ui.dart';
import 'package:race_presentation_protocol/race_session.dart';

import 'race_choice.dart';

/// The pre-start window's «Персонажи» panel (H3, ADR-0025; owner
/// 2026-12-24: "a separate panel and a button to open it on the start screen
/// to choose the skills, characteristics and psychology of drivers and
/// horses"). Psychology is the GDD's (§7): the worldview's three axes and the
/// six mental characteristics; beside them the four physical ones, skills
/// from the roster's list and traits. Changes hold for this race only.
class CharactersPanel extends StatefulWidget {
  const CharactersPanel({
    super.key,
    required this.choice,
    required this.change,
  });

  final RaceChoice choice;

  /// Applies an edit to [choice] and redraws the window.
  final void Function(void Function() edit) change;

  static const attributeNames = {
    'tenderness': 'Нежность',
    'temperament': 'Темперамент',
    'intelligence': 'Интеллект',
    'pride': 'Гордость',
    'will': 'Воля',
    'charisma': 'Харизма',
    'strength': 'Сила',
    'agility': 'Ловкость',
    'endurance': 'Выносливость',
    'beauty': 'Красота',
  };

  static const othersNames = {
    'kind': 'Добрый',
    'selfish': 'Эгоистичный',
    'evil': 'Злой',
  };
  static const rulesNames = {
    'principled': 'Порядочный',
    'conformist': 'Конформист',
    'chaotic': 'Хаотичный',
  };
  static const emotionsNames = {
    'passionate': 'Пылкий',
    'balanced': 'Уравновешенный',
    'quiet': 'Тихий',
  };

  @override
  State<CharactersPanel> createState() => _CharactersPanelState();
}

class _CharactersPanelState extends State<CharactersPanel> {
  String? _selected;

  RaceChoice get _choice => widget.choice;
  RosterSummary get _roster => _choice.roster;

  @override
  Widget build(BuildContext context) {
    final theme = Theme.of(context);
    final racing = _choice.racing;
    final all = [
      for (final e in [..._roster.drivers, ..._roster.horses])
        if (_roster.values.containsKey(e.id)) e.id,
    ];
    if (all.isEmpty) {
      return const Center(child: Text('В составе нет значений персонажей.'));
    }
    // Who races first, then the rest; drivers before horses in each.
    final ids = [
      ...all.where(racing.contains),
      ...all.where((id) => !racing.contains(id)),
    ];
    final selected = ids.contains(_selected) ? _selected! : ids.first;
    return Row(
      key: const Key('characters'),
      crossAxisAlignment: CrossAxisAlignment.stretch,
      children: [
        SizedBox(
          width: 230,
          child: ListView(
            padding: const EdgeInsets.symmetric(vertical: 8),
            children: [
              for (final id in ids)
                ListTile(
                  key: Key('character-$id'),
                  dense: true,
                  selected: id == selected,
                  selectedTileColor: theme.colorScheme.primaryContainer
                      .withValues(alpha: 0.5),
                  leading: Icon(
                    _choice.valuesOf(id)?.role == 'horse'
                        ? Icons.pets_outlined
                        : Icons.person_outline,
                    size: 20,
                  ),
                  title: Text(_roster.nameOf(id)),
                  subtitle: Text(
                    [
                      if (racing.contains(id)) 'в заезде',
                      if (_changed(id)) 'изменён',
                    ].join(' · '),
                  ),
                  onTap: () => setState(() => _selected = id),
                ),
            ],
          ),
        ),
        const VerticalDivider(width: 1),
        Expanded(child: _editor(theme, selected, ids)),
      ],
    );
  }

  /// The character's own values or its relationships differ from the
  /// roster's.
  bool _changed(String id) =>
      _choice.edits.containsKey(id) ||
      _choice.relationEdits.keys.any(
        (p) =>
            p.$1 == id &&
            _choice.racing.contains(p.$1) &&
            _choice.racing.contains(p.$2),
      );

  Widget _editor(ThemeData theme, String id, List<String> ids) {
    final values = _choice.valuesOf(id)!;
    final role = values.role;
    final title = theme.textTheme.titleSmall;
    void edit(void Function(CharacterValues v) change) =>
        widget.change(() => _choice.edit(id, change));

    Widget stepper(
      String key,
      String label,
      int value,
      void Function(int) set,
    ) => SizedBox(
      width: 250,
      child: Row(
        children: [
          Expanded(child: Text(label)),
          IconButton(
            key: Key('$key-minus'),
            visualDensity: VisualDensity.compact,
            onPressed: value > 1 ? () => set(value - 1) : null,
            icon: const Icon(Icons.remove),
          ),
          SizedBox(
            width: 22,
            child: Text(
              '$value',
              key: Key(key),
              textAlign: TextAlign.center,
              style: theme.textTheme.titleSmall,
            ),
          ),
          IconButton(
            key: Key('$key-plus'),
            visualDensity: VisualDensity.compact,
            onPressed: value < 6 ? () => set(value + 1) : null,
            icon: const Icon(Icons.add),
          ),
        ],
      ),
    );

    Widget axis(
      String key,
      String label,
      Map<String, String> names,
      String value,
      Worldview Function(String) next,
    ) => Padding(
      padding: const EdgeInsets.only(bottom: 8),
      child: Wrap(
        crossAxisAlignment: WrapCrossAlignment.center,
        spacing: 12,
        runSpacing: 4,
        children: [
          SizedBox(width: 160, child: Text(label)),
          SegmentedButton<String>(
            key: Key('worldview-$key'),
            showSelectedIcon: false,
            segments: [
              for (final e in names.entries)
                ButtonSegment(value: e.key, label: Text(e.value)),
            ],
            selected: {value},
            onSelectionChanged: (v) => edit((c) => c.worldview = next(v.first)),
          ),
        ],
      ),
    );

    final skills = [
      for (final s in _roster.skillList)
        if (s.roles.contains(role)) s,
    ];
    // Skills the character has that the list does not name (a roster
    // without a list) are shown too.
    final extra = [
      for (final k in values.skills.keys)
        if (!skills.any((s) => s.id == k)) k,
    ];
    final traits = [
      for (final t in _roster.traitList)
        if (t.roles.contains(role)) t,
    ];
    return SingleChildScrollView(
      key: Key('character-editor-$id'),
      padding: const EdgeInsets.all(16),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          Row(
            children: [
              Expanded(
                child: Text(
                  '${_roster.nameOf(id)} · ${role == 'horse' ? 'лошадь' : 'возница'}',
                  style: theme.textTheme.titleMedium,
                ),
              ),
              TextButton.icon(
                key: const Key('character-reset'),
                onPressed: _changed(id)
                    ? () => widget.change(() {
                        _choice.edits.remove(id);
                        _choice.relationEdits.removeWhere((p, _) => p.$1 == id);
                      })
                    : null,
                icon: const Icon(Icons.undo),
                label: const Text('Как в составе'),
              ),
            ],
          ),
          Text(
            'Изменения действуют только в этом заезде.',
            style: theme.textTheme.bodySmall,
          ),
          const SizedBox(height: 12),
          Text('Мировоззрение', style: title),
          const SizedBox(height: 6),
          axis(
            'others',
            'Отношение к другим',
            CharactersPanel.othersNames,
            values.worldview.others,
            (v) => values.worldview.copyWith(others: v),
          ),
          axis(
            'rules',
            'Правила и нормы',
            CharactersPanel.rulesNames,
            values.worldview.rules,
            (v) => values.worldview.copyWith(rules: v),
          ),
          axis(
            'emotions',
            'Выражение эмоций',
            CharactersPanel.emotionsNames,
            values.worldview.emotions,
            (v) => values.worldview.copyWith(emotions: v),
          ),
          const SizedBox(height: 8),
          Text('Ментальные характеристики', style: title),
          Wrap(
            spacing: 16,
            children: [
              for (final key in CharacterValues.mentalKeys)
                stepper(
                  'attr-$key',
                  CharactersPanel.attributeNames[key]!,
                  values.attributes[key]!,
                  (v) => edit((c) => c.attributes[key] = v),
                ),
            ],
          ),
          const SizedBox(height: 8),
          Text('Физические характеристики', style: title),
          Wrap(
            spacing: 16,
            children: [
              for (final key in CharacterValues.physicalKeys)
                stepper(
                  'attr-$key',
                  CharactersPanel.attributeNames[key]!,
                  values.attributes[key]!,
                  (v) => edit((c) => c.attributes[key] = v),
                ),
            ],
          ),
          const SizedBox(height: 8),
          Text('Навыки', style: title),
          Text(
            'Без отметки навык считается средним (3). Список навыков '
            'предварительный, гонка пока читает только управление колесницей.',
            style: theme.textTheme.bodySmall,
          ),
          Wrap(
            spacing: 16,
            children: [
              for (final s in skills)
                stepper(
                  'skill-${s.id}',
                  s.name,
                  values.skills[s.id] ?? 3,
                  (v) => edit((c) => c.skills[s.id] = v),
                ),
              for (final k in extra)
                stepper(
                  'skill-$k',
                  k,
                  values.skills[k]!,
                  (v) => edit((c) => c.skills[k] = v),
                ),
            ],
          ),
          if (traits.isNotEmpty || values.traits.isNotEmpty) ...[
            const SizedBox(height: 8),
            Text('Черты', style: title),
            const SizedBox(height: 4),
            Wrap(
              spacing: 6,
              runSpacing: 6,
              children: [
                for (final t in [
                  ...traits.map((t) => t.id),
                  for (final t in values.traits)
                    if (!traits.any((e) => e.id == t)) t,
                ])
                  FilterChip(
                    key: Key('trait-$t'),
                    label: Text(_roster.catalogName(t)),
                    selected: values.traits.contains(t),
                    onSelected: (on) => edit((c) {
                      if (on) {
                        if (!c.traits.contains(t)) c.traits.add(t);
                      } else {
                        c.traits.remove(t);
                      }
                    }),
                  ),
              ],
            ),
          ],
          const SizedBox(height: 12),
          _relations(theme, id, ids),
        ],
      ),
    );
  }

  /// H4 (ADR-0026): how [id] relates to each other character in the race,
  /// three values −3..+3 (GDD §11). Directed: the other way round is edited
  /// at the other character.
  Widget _relations(ThemeData theme, String id, List<String> ids) {
    final racing = _choice.racing;
    final title = theme.textTheme.titleSmall;
    final name = _roster.nameOf(id);
    if (!racing.contains(id)) {
      return Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          Text('Отношения', style: title),
          Text(
            '$name не в заезде: отношения правятся у тех, кто в заезде.',
            style: theme.textTheme.bodySmall,
          ),
        ],
      );
    }
    final others = [
      for (final o in ids)
        if (o != id && racing.contains(o)) o,
    ];
    String shown(int v) => v > 0 ? '+$v' : (v < 0 ? '−${-v}' : '0');
    Widget cell(String other, String key) {
      final rel = _choice.relationOf(id, other);
      final v = rel[key];
      void set(int next) => widget.change(
        () => _choice.setRelation(id, other, rel.withValue(key, next)),
      );
      return SizedBox(
        width: 112,
        child: Row(
          mainAxisAlignment: MainAxisAlignment.center,
          children: [
            IconButton(
              key: Key('rel-$other-$key-minus'),
              visualDensity: VisualDensity.compact,
              iconSize: 18,
              onPressed: v > -3 ? () => set(v - 1) : null,
              icon: const Icon(Icons.remove),
            ),
            SizedBox(
              width: 24,
              child: Text(
                shown(v),
                key: Key('rel-$other-$key'),
                textAlign: TextAlign.center,
                style: theme.textTheme.titleSmall?.copyWith(
                  color: v > 0
                      ? theme.colorScheme.primary
                      : (v < 0 ? theme.colorScheme.error : null),
                ),
              ),
            ),
            IconButton(
              key: Key('rel-$other-$key-plus'),
              visualDensity: VisualDensity.compact,
              iconSize: 18,
              onPressed: v < 3 ? () => set(v + 1) : null,
              icon: const Icon(Icons.add),
            ),
          ],
        ),
      );
    }

    const headers = ['Привязанность', 'Доверие', 'Признание'];
    final small = theme.textTheme.labelSmall;
    return LayoutBuilder(
      builder: (context, box) {
        final wide = box.maxWidth >= 160 + 3 * 112;
        Widget header() => Row(
          children: [
            if (wide) const SizedBox(width: 160),
            for (final h in headers)
              SizedBox(
                width: 112,
                child: Text(h, textAlign: TextAlign.center, style: small),
              ),
          ],
        );
        Widget cells(String other) => Row(
          mainAxisSize: MainAxisSize.min,
          children: [for (final k in Relation.keys) cell(other, k)],
        );
        return Column(
          key: const Key('relations'),
          crossAxisAlignment: CrossAxisAlignment.start,
          children: [
            Text('Отношения к другим в заезде', style: title),
            Text(
              'Как $name относится к каждому, от −3 до +3; без отметки 0. '
              'Обратное отношение правится у другого.',
              style: theme.textTheme.bodySmall,
            ),
            const SizedBox(height: 6),
            header(),
            for (final other in others)
              wide
                  ? Row(
                      key: Key('relation-$other'),
                      children: [
                        SizedBox(
                          width: 160,
                          child: Text(
                            _roster.nameOf(other),
                            overflow: TextOverflow.ellipsis,
                          ),
                        ),
                        cells(other),
                      ],
                    )
                  : Padding(
                      key: Key('relation-$other'),
                      padding: const EdgeInsets.only(top: 4),
                      child: Column(
                        crossAxisAlignment: CrossAxisAlignment.start,
                        children: [Text(_roster.nameOf(other)), cells(other)],
                      ),
                    ),
          ],
        );
      },
    );
  }
}
