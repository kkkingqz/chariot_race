// SVG glyph loading adapted from wspinger apps/wspinger_app/lib/map/map_glyphs.dart
// (copied with the owner's permission, 2026-12-20): same symbol format (48x48,
// <path> elements, fill/stroke="currentColor"), but parsed into plain path
// commands so that Prepare stays pure Dart and the painter sees no SVG.
import 'package:path_parsing/path_parsing.dart';
import 'package:race_prepared_frame/race_prepared_frame.dart';
import 'package:xml/xml.dart';

/// Glyph IDs the preparer asks for. A missing glyph is simply not drawn.
abstract final class GlyphIds {
  /// Crew glyph by horses per crew, e.g. `chariot-2`; falls back to [chariot].
  static String chariotFor(int horses) => 'chariot-$horses';
  static const chariot = 'chariot';

  /// Badge glyph for a semantic badge, e.g. `badge-injury`.
  static String badge(String badgeId) => 'badge-$badgeId';
}

final class GlyphCatalog {
  const GlyphCatalog._(this._glyphs);

  static const empty = GlyphCatalog._({});

  /// Parses SVG texts by glyph ID.
  factory GlyphCatalog.fromSvg(Map<String, String> svgById) => GlyphCatalog._({
    for (final entry in svgById.entries) entry.key: parseSvgGlyph(entry.value),
  });

  final Map<String, List<GlyphShape>> _glyphs;

  List<GlyphShape>? operator [](String id) => _glyphs[id];

  Iterable<String> get ids => _glyphs.keys;
}

/// Shapes of one symbol: every `<path>` of the root element. A path takes the
/// glyph colour where its fill or stroke is `currentColor`.
List<GlyphShape> parseSvgGlyph(String svg) {
  final document = XmlDocument.parse(svg);
  return List.unmodifiable([
    for (final element in document.rootElement.findAllElements('path'))
      _parseShape(element),
  ]);
}

GlyphShape _parseShape(XmlElement element) {
  final proxy = _CommandProxy();
  writeSvgPathDataToPath(element.getAttribute('d'), proxy);
  final stroke = element.getAttribute('stroke') == 'currentColor';
  return GlyphShape(
    List.unmodifiable(proxy.commands),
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
