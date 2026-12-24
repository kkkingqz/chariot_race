import 'package:material_ui/material_ui.dart';
import 'package:race_presentation_protocol/race_presentation_protocol.dart';
import 'package:race_vector_prepare/race_vector_prepare.dart';

/// H5 (ADR-0027; owner 2026-12-24: each section type its own colour and a
/// legend, no labels on the map). The colours are the map's own tokens, so
/// the legend matches the map in either theme.
abstract final class SectionColors {
  static Color of(SectionKind kind, RaceTheme theme) =>
      Color(theme[sectionColorToken(kind)].value);

  static String name(SectionKind kind) => switch (kind) {
    SectionKind.straight => 'Прямая',
    SectionKind.turn => 'Поворот',
    SectionKind.rough => 'Неровный участок',
    SectionKind.obstacle => 'Препятствие',
    SectionKind.narrow => 'Сужение',
  };
}

/// A square of a section type's colour, edged so a pale one still shows.
class SectionSwatch extends StatelessWidget {
  const SectionSwatch({
    super.key,
    required this.kind,
    required this.theme,
    this.size = 14,
    this.child,
  });

  final SectionKind kind;
  final RaceTheme theme;
  final double size;
  final Widget? child;

  @override
  Widget build(BuildContext context) => Container(
    width: size,
    height: size,
    alignment: Alignment.center,
    decoration: BoxDecoration(
      color: SectionColors.of(kind, theme),
      borderRadius: BorderRadius.circular(3),
      border: Border.all(color: Color(theme['arena.sand.line'].value)),
    ),
    child: child,
  );
}

/// The legend of the section types a track has, in the order they first
/// come along the track.
class SectionLegend extends StatelessWidget {
  const SectionLegend({super.key, required this.kinds, required this.theme});

  /// The track's sections' kinds, in track order (repeats are shown once).
  final Iterable<SectionKind> kinds;
  final RaceTheme theme;

  @override
  Widget build(BuildContext context) {
    final shown = <SectionKind>{...kinds};
    final style = Theme.of(context).textTheme.bodySmall;
    return Wrap(
      key: const Key('section-legend'),
      spacing: 12,
      runSpacing: 4,
      children: [
        for (final kind in shown)
          Row(
            key: Key('legend-${kind.name}'),
            mainAxisSize: MainAxisSize.min,
            children: [
              SectionSwatch(kind: kind, theme: theme),
              const SizedBox(width: 5),
              Text(SectionColors.name(kind), style: style),
            ],
          ),
      ],
    );
  }
}
