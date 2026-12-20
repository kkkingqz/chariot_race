import 'package:race_prepared_frame/race_prepared_frame.dart';

import 'glyph_catalog.dart';

/// Colour tokens of the race picture. Values are style; the set of tokens is
/// the contract between Prepare and the art (graphics task supplies styles).
final class RaceTheme {
  const RaceTheme({
    required this.canvas,
    required this.infield,
    required this.track,
    required this.trackEdge,
    required this.laneLine,
    required this.sectionTick,
    required this.startFinish,
    required this.label,
    required this.secondaryLabel,
    required this.accent,
    required this.crewColors,
    required this.crewGlyph,
    required this.crewRing,
    required this.finished,
    required this.out,
    required this.badge,
    required this.badgeGlyph,
  });

  final Argb canvas;
  final Argb infield;
  final Argb track;
  final Argb trackEdge;
  final Argb laneLine;
  final Argb sectionTick;
  final Argb startFinish;
  final Argb label;
  final Argb secondaryLabel;
  final Argb accent;

  /// Plate colour per crew, by crew order in begin (cycled).
  final List<Argb> crewColors;
  final Argb crewGlyph;
  final Argb crewRing;

  /// Ring of a crew that finished.
  final Argb finished;

  /// Plate of a crew out of the race (dnf, withdrawn, incapacitated).
  final Argb out;
  final Argb badge;
  final Argb badgeGlyph;

  Argb crewColor(int index) => crewColors[index % crewColors.length];

  /// Neutral schematic theme. Map tokens are taken from wspinger
  /// design/tokens/StateColors.md (light): canvas, grid, line, label,
  /// secondary label, accent. The race-specific values are placeholders until
  /// the chosen art style supplies its tokens.
  static const schematicLight = RaceTheme(
    canvas: Argb(0xffffffff),
    infield: Argb(0xfff1f3f4),
    track: Argb(0xffe3e5e8),
    trackEdge: Argb(0xff80868b),
    laneLine: Argb(0xffffffff),
    sectionTick: Argb(0xff80868b),
    startFinish: Argb(0xff202124),
    label: Argb(0xff202124),
    secondaryLabel: Argb(0xff5f6368),
    accent: Argb(0xff2563eb),
    crewColors: [
      Argb(0xff2563eb),
      Argb(0xffd93025),
      Argb(0xff1e8e3e),
      Argb(0xffb06000),
    ],
    crewGlyph: Argb(0xffffffff),
    crewRing: Argb(0xff202124),
    finished: Argb(0xff1e8e3e),
    out: Argb(0xff9aa0a6),
    badge: Argb(0xffb06000),
    badgeGlyph: Argb(0xffffffff),
  );
}

/// Everything Prepare resolves IDs against; immutable for one race (GV2
/// "one immutable content snapshot").
final class VectorContent {
  const VectorContent({
    this.theme = RaceTheme.schematicLight,
    this.glyphs = GlyphCatalog.empty,
    this.laneWidthMeters = 1.5,
    this.crewRadiusMeters = 1.1,
    this.labelSizeMeters = 1.2,
    this.effectWindowTicks = 10,
  });

  final RaceTheme theme;
  final GlyphCatalog glyphs;

  /// Nominal lane width for drawing; the protocol has no lane geometry in v1.
  final double laneWidthMeters;
  final double crewRadiusMeters;
  final double labelSizeMeters;

  /// How long after its tick an effect stays highlighted.
  final int effectWindowTicks;
}
