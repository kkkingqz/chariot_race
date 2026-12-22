// SVG glyph loading adapted from wspinger apps/wspinger_app/lib/map/map_glyphs.dart
// (copied with the owner's permission, 2026-12-20): same symbol format
// (<path> elements, fill/stroke="currentColor"), parsed into plain path
// commands so Prepare stays pure Dart. Arena symbols add a data-role per path
// (viewer/design/symbols/SymbolSpec.md); Prepare resolves roles to colours.
import 'package:path_parsing/path_parsing.dart';
import 'package:race_prepared_frame/race_prepared_frame.dart';
import 'package:xml/xml.dart';

/// Glyph IDs as the Arena symbol files are named (folder/name.svg -> name).
abstract final class GlyphIds {
  /// Chariot by horses per crew; unknown counts use the biga (SymbolSpec).
  static String chariotFor(int horses) => switch (horses) {
    1 => 'chariot-single',
    4 => 'chariot-quadriga',
    _ => 'chariot-biga',
  };
  static const chariotWrecked = 'chariot-wrecked';
  static const meta = 'meta';
  static const obstacle = 'obstacle';
  static const lapCounter = 'lap-counter';

  /// Badge glyph for a snapshot badge or crew state, e.g. `badge-injury`.
  static String badge(String id) => 'badge-$id';

  /// Effect glyph for an effectId, e.g. `effect-contact`.
  static String effect(String id) => 'effect-$id';

  /// ID of a symbol file of the Arena set: `crew/chariot-biga.svg` ->
  /// `chariot-biga`, `badges/injury.svg` -> `badge-injury`,
  /// `effects/contact.svg` -> `effect-contact`. Other folders keep the name.
  static String forAsset(String folder, String fileName) {
    final name = fileName.endsWith('.svg')
        ? fileName.substring(0, fileName.length - 4)
        : fileName;
    return switch (folder) {
      'badges' => badge(name),
      'effects' => effect(name),
      _ => name,
    };
  }

  /// Folders of the Arena symbol set.
  static const folders = ['crew', 'track', 'badges', 'effects'];
}

/// One path of a symbol before colours are resolved.
final class SvgShape {
  const SvgShape(
    this.commands, {
    this.role,
    required this.fill,
    this.strokeWidth,
  });

  final List<PathCommand> commands;

  /// `data-role`, or null for a single-colour (wspinger) symbol.
  final String? role;
  final bool fill;
  final double? strokeWidth;
}

final class SvgGlyph {
  const SvgGlyph(this.shapes, this.unitsPerGlyph);

  final List<SvgShape> shapes;

  /// Width of the viewBox: 48 for crew/track/effects, 16 for badges.
  final double unitsPerGlyph;
}

final class GlyphCatalog {
  const GlyphCatalog._(this._glyphs);

  static const empty = GlyphCatalog._({});

  /// Parses SVG texts by glyph ID.
  factory GlyphCatalog.fromSvg(Map<String, String> svgById) => GlyphCatalog._({
    for (final entry in svgById.entries) entry.key: parseSvgGlyph(entry.value),
  });

  final Map<String, SvgGlyph> _glyphs;

  SvgGlyph? operator [](String id) => _glyphs[id];

  Iterable<String> get ids => _glyphs.keys;
}

/// Shapes of one symbol: every `<path>` of the document, in file order.
SvgGlyph parseSvgGlyph(String svg) {
  final root = XmlDocument.parse(svg).rootElement;
  final viewBox = root.getAttribute('viewBox')?.split(RegExp(r'[\s,]+'));
  final units = viewBox != null && viewBox.length == 4
      ? double.parse(viewBox[2])
      : double.parse(root.getAttribute('width') ?? '48');
  return SvgGlyph(
    List.unmodifiable([
      for (final element in root.findAllElements('path')) _parseShape(element),
    ]),
    units,
  );
}

SvgShape _parseShape(XmlElement element) {
  final proxy = _CommandProxy();
  writeSvgPathDataToPath(element.getAttribute('d'), proxy);
  final stroke = element.getAttribute('stroke') == 'currentColor';
  return SvgShape(
    List.unmodifiable(proxy.commands),
    role: element.getAttribute('data-role'),
    fill: element.getAttribute('fill') == 'currentColor',
    strokeWidth: stroke
        ? double.parse(element.getAttribute('stroke-width') ?? '1')
        : null,
  );
}

final class _CommandProxy implements PathProxy {
  final commands = <PathCommand>[];

  @override
  void moveTo(double x, double y) => commands.add(MoveTo(Point(x, y)));

  @override
  void lineTo(double x, double y) => commands.add(LineTo(Point(x, y)));

  @override
  void cubicTo(
    double x1,
    double y1,
    double x2,
    double y2,
    double x3,
    double y3,
  ) => commands.add(CubicTo(Point(x1, y1), Point(x2, y2), Point(x3, y3)));

  @override
  void close() => commands.add(const ClosePath());
}
