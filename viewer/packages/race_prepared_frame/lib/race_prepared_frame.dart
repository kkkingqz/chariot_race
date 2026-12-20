/// Self-contained prepared drawing operations (ADR-0005 p.5, modelled on
/// GV2 FGV2PreparedPresentationTransaction).
///
/// Every value is already resolved: colours, geometry in world metres, glyph
/// outlines. The painter reads only these types; it never sees the protocol,
/// snapshots, themes or catalogs, and this package depends on nothing.
library;

/// ARGB colour as 0xAARRGGBB.
extension type const Argb(int value) {
  int get alpha => (value >> 24) & 0xFF;
}

final class Point {
  const Point(this.x, this.y);

  final double x;
  final double y;

  @override
  bool operator ==(Object other) =>
      other is Point && other.x == x && other.y == y;

  @override
  int get hashCode => Object.hash(x, y);

  @override
  String toString() => 'Point($x, $y)';
}

final class Bounds {
  const Bounds(this.left, this.top, this.right, this.bottom);

  final double left;
  final double top;
  final double right;
  final double bottom;

  double get width => right - left;
  double get height => bottom - top;
}

/// One command of a path outline, in the coordinates of its owner.
sealed class PathCommand {
  const PathCommand();
}

final class MoveTo extends PathCommand {
  const MoveTo(this.to);
  final Point to;
}

final class LineTo extends PathCommand {
  const LineTo(this.to);
  final Point to;
}

final class CubicTo extends PathCommand {
  const CubicTo(this.control1, this.control2, this.to);
  final Point control1;
  final Point control2;
  final Point to;
}

final class ClosePath extends PathCommand {
  const ClosePath();
}

/// Stroke settings. Width is in world metres unless [screenWidth] is true,
/// then in logical pixels regardless of zoom (hairlines, outlines).
final class Stroke {
  const Stroke(this.color, this.width, {this.screenWidth = false, this.dash});

  final Argb color;
  final double width;
  final bool screenWidth;

  /// Alternating on/off lengths, same units as [width]; null for solid.
  final List<double>? dash;
}

/// One shape of a glyph with its colours already resolved (a glyph may use
/// several colours). Coordinates and stroke widths are glyph units
/// (0..[PreparedGlyph.unitsPerGlyph]); shapes are drawn in list order.
final class GlyphShape {
  const GlyphShape(this.commands, {this.fill, this.stroke});

  final List<PathCommand> commands;
  final Argb? fill;

  /// Width in glyph units; [Stroke.screenWidth] is ignored inside glyphs.
  final Stroke? stroke;
}

/// Closed set of operations; the painter must handle every one (exhaustive switch).
sealed class PreparedOp {
  const PreparedOp();
}

final class PreparedPath extends PreparedOp {
  const PreparedPath(this.commands, {this.fill, this.stroke});

  final List<PathCommand> commands;
  final Argb? fill;
  final Stroke? stroke;
}

final class PreparedCircle extends PreparedOp {
  const PreparedCircle(this.center, this.radius, {this.fill, this.stroke});

  final Point center;

  /// World metres.
  final double radius;
  final Argb? fill;
  final Stroke? stroke;
}

/// A glyph placed in the world: centred on [center], rotated by [rotation]
/// (radians, from +x towards +y), scaled so the glyph box is [size] world
/// metres wide.
final class PreparedGlyph extends PreparedOp {
  const PreparedGlyph(
    this.shapes, {
    required this.center,
    required this.rotation,
    required this.size,
    this.unitsPerGlyph = 48,
  });

  final List<GlyphShape> shapes;
  final Point center;
  final double rotation;
  final double size;
  final double unitsPerGlyph;
}

enum TextAnchor { center, left, right }

/// Text in world space. [size] is the font size in world metres; the painter
/// may hide text whose on-screen size is under its threshold.
final class PreparedText extends PreparedOp {
  const PreparedText(
    this.text, {
    required this.position,
    required this.size,
    required this.color,
    this.anchor = TextAnchor.center,
    this.bold = false,
    this.plate,
  });

  final String text;
  final Point position;
  final double size;
  final Argb color;
  final TextAnchor anchor;
  final bool bold;

  /// Background plate behind the text, or null.
  final Argb? plate;
}

/// Everything the painter needs for one picture, bottom layer first.
final class PreparedFrame {
  const PreparedFrame({
    required this.background,
    required this.bounds,
    required this.ops,
    required this.revision,
    required this.tick,
  });

  final Argb background;

  /// World area the content occupies, for "fit to view".
  final Bounds bounds;
  final List<PreparedOp> ops;

  /// Copied from the snapshot for diagnostics; the painter does not branch on them.
  final int revision;
  final int tick;
}
