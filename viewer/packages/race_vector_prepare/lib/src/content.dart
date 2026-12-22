import 'package:race_prepared_frame/race_prepared_frame.dart';

import 'arena_tokens.dart';
import 'glyph_catalog.dart';

/// Circus factions that colour crews (Arena style). The protocol has no
/// faction field yet, so crews take them in begin order (unconfirmed rule).
const List<String> arenaFactions = ['red', 'blue', 'green', 'white'];

/// Colour tokens by name, as in viewer/design/tokens/RaceColors.md.
final class RaceTheme {
  const RaceTheme(this._tokens);

  final Map<String, int> _tokens;

  static const arenaLight = RaceTheme(ArenaTokens.light);
  static const arenaDark = RaceTheme(ArenaTokens.dark);

  /// Colour of [token]. A missing token is a programming error: the token
  /// tables are generated and tests check every token Prepare uses.
  Argb operator [](String token) {
    final value = _tokens[token];
    if (value == null) {
      throw ArgumentError.value(token, 'token', 'unknown colour token');
    }
    return Argb(value);
  }

  bool has(String token) => _tokens.containsKey(token);

  String factionFor(int crewIndex) =>
      arenaFactions[crewIndex % arenaFactions.length];

  /// Resolves a glyph path role (SymbolSpec "Роли в глифах") to a colour.
  /// [crewPrefix] is `crew.<faction>` or `crew.out` for crew glyphs.
  Argb role(String? role, {String crewPrefix = 'crew.out', Argb? fallback}) {
    switch (role) {
      case null:
        return fallback ?? this['arena.label'];
      case 'body' || 'edge':
        return this['$crewPrefix.$role'];
      case 'badgeGlyph':
        return this['badge.glyph'];
      case 'fxWarning' ||
          'fxDanger' ||
          'fxPositive' ||
          'fxNeutral' ||
          'fxGlyph':
        return this['fx.${role.substring(2, 3).toLowerCase()}${role.substring(3)}'];
      default:
        return this['glyph.$role'];
    }
  }
}

/// Everything Prepare resolves IDs against; immutable for one race (GV2
/// "one immutable content snapshot").
final class VectorContent {
  const VectorContent({
    this.theme = RaceTheme.arenaLight,
    this.glyphs = GlyphCatalog.empty,
    this.laneWidthMeters = 1.5,
    this.labelSizeMeters = 1.0,
    this.effectWindowSeconds = 1.0,
  });

  final RaceTheme theme;
  final GlyphCatalog glyphs;

  /// Nominal lane width for drawing; the protocol has no lane geometry in v1.
  final double laneWidthMeters;
  final double labelSizeMeters;

  /// How long after it happened an effect is shown, in race time (the
  /// tick length differs between races).
  final double effectWindowSeconds;

  /// Scene unit of the Arena spec: one lane is 16 units.
  double get sceneUnit => laneWidthMeters / 16;
}
