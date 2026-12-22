// Apply step (ADR-0005 p.5, modelled on GV2 FGV2PresentationApply): draws a
// PreparedFrame and nothing else. This library may import only Flutter and
// race_prepared_frame; tools/check_structure.py refuses protocol or prepare
// imports here, so the painter cannot reach snapshots, themes or catalogs.
import 'dart:ui' as ui;

import 'package:flutter/widgets.dart';
import 'package:race_prepared_frame/race_prepared_frame.dart' as frame;

import 'view_camera.dart';

/// Text whose on-screen size is under this many logical pixels is hidden,
/// like map labels in wspinger.
const double minTextPixels = 6;

class PreparedFramePainter extends CustomPainter {
  PreparedFramePainter(this.prepared, this.camera, {this.fontFamily = 'Inter'});

  final frame.PreparedFrame prepared;
  final ViewCamera camera;
  final String fontFamily;

  // Paths of static layers repeat every frame: convert each list once.
  static final Expando<ui.Path> _paths = Expando<ui.Path>();

  @override
  void paint(Canvas canvas, Size size) {
    canvas.drawColor(_color(prepared.background), BlendMode.src);
    canvas.save();
    canvas.scale(camera.zoom);
    canvas.translate(-camera.origin.dx, -camera.origin.dy);
    final texts = <frame.PreparedText>[];
    for (final op in prepared.ops) {
      switch (op) {
        case frame.PreparedPath():
          _drawPath(canvas, _path(op.commands), op.fill, op.stroke);
        case frame.PreparedCircle():
          final circle = ui.Path()
            ..addOval(
              Rect.fromCircle(center: _offset(op.center), radius: op.radius),
            );
          _drawPath(canvas, circle, op.fill, op.stroke);
        case frame.PreparedGlyph():
          _drawGlyph(canvas, op);
        case frame.PreparedText():
          texts.add(op); // Drawn in screen space below, on top of everything.
      }
    }
    canvas.restore();
    for (final text in texts) {
      _drawText(canvas, text);
    }
  }

  void _drawPath(
    Canvas canvas,
    ui.Path path,
    frame.Argb? fill,
    frame.Stroke? stroke,
  ) {
    if (fill != null) {
      canvas.drawPath(path, Paint()..color = _color(fill));
    }
    if (stroke == null) return;
    final scale = stroke.screenWidth ? 1 / camera.zoom : 1.0;
    final paint = Paint()
      ..color = _color(stroke.color)
      ..style = PaintingStyle.stroke
      ..strokeWidth = stroke.width * scale
      ..strokeCap = StrokeCap.round
      ..strokeJoin = StrokeJoin.round;
    final dash = stroke.dash;
    canvas.drawPath(
      dash == null ? path : _dashed(path, [for (final d in dash) d * scale]),
      paint,
    );
  }

  void _drawGlyph(Canvas canvas, frame.PreparedGlyph glyph) {
    canvas.save();
    canvas.translate(glyph.center.x, glyph.center.y);
    canvas.rotate(glyph.rotation);
    final scale = glyph.size / glyph.unitsPerGlyph;
    canvas.scale(scale);
    canvas.translate(-glyph.unitsPerGlyph / 2, -glyph.unitsPerGlyph / 2);
    for (final shape in glyph.shapes) {
      final path = _path(shape.commands);
      if (shape.fill case final fill?) {
        canvas.drawPath(path, Paint()..color = _color(fill));
      }
      if (shape.stroke case final stroke?) {
        canvas.drawPath(
          path,
          Paint()
            ..color = _color(stroke.color)
            ..style = PaintingStyle.stroke
            ..strokeWidth = stroke.width
            ..strokeCap = StrokeCap.round
            ..strokeJoin = StrokeJoin.round,
        );
      }
    }
    canvas.restore();
  }

  void _drawText(Canvas canvas, frame.PreparedText text) {
    final fontSize = text.size * camera.zoom;
    if (fontSize < minTextPixels) return;
    final painter = TextPainter(
      text: TextSpan(
        text: text.text,
        style: TextStyle(
          color: _color(text.color),
          fontSize: fontSize,
          fontFamily: fontFamily,
          // The app bundles one face, Inter Medium; official places stand
          // out by colour (arena.label), not by weight.
          fontWeight: FontWeight.w500,
          height: 1.2,
        ),
      ),
      textDirection: TextDirection.ltr,
      maxLines: 1,
    )..layout();
    final at = camera.screenAt(_offset(text.position));
    final dx = switch (text.anchor) {
      frame.TextAnchor.center => -painter.width / 2,
      frame.TextAnchor.left => 0.0,
      frame.TextAnchor.right => -painter.width,
    };
    final topLeft = at + Offset(dx, -painter.height / 2);
    if (text.plate case final plate?) {
      final pad = fontSize * 0.25;
      canvas.drawRRect(
        RRect.fromRectAndRadius(
          (topLeft & painter.size).inflate(pad),
          Radius.circular(pad),
        ),
        Paint()..color = _color(plate),
      );
    }
    painter.paint(canvas, topLeft);
    painter.dispose();
  }

  static ui.Path _path(List<frame.PathCommand> commands) =>
      _paths[commands] ??= _buildPath(commands);

  static ui.Path _buildPath(List<frame.PathCommand> commands) {
    final path = ui.Path();
    for (final command in commands) {
      switch (command) {
        case frame.MoveTo(:final to):
          path.moveTo(to.x, to.y);
        case frame.LineTo(:final to):
          path.lineTo(to.x, to.y);
        case frame.CubicTo(:final control1, :final control2, :final to):
          path.cubicTo(
            control1.x,
            control1.y,
            control2.x,
            control2.y,
            to.x,
            to.y,
          );
        case frame.ClosePath():
          path.close();
      }
    }
    return path;
  }

  static ui.Path _dashed(ui.Path source, List<double> pattern) {
    final total = pattern.fold(0.0, (a, b) => a + b);
    if (total <= 0) return source;
    final out = ui.Path();
    for (final metric in source.computeMetrics()) {
      var distance = 0.0;
      var index = 0;
      while (distance < metric.length) {
        final length = pattern[index % pattern.length];
        if (index.isEven) {
          out.addPath(
            metric.extractPath(distance, distance + length),
            Offset.zero,
          );
        }
        distance += length;
        index++;
      }
    }
    return out;
  }

  static Offset _offset(frame.Point point) => Offset(point.x, point.y);

  static Color _color(frame.Argb argb) => Color(argb.value);

  @override
  bool shouldRepaint(PreparedFramePainter oldDelegate) =>
      !identical(oldDelegate.prepared, prepared) ||
      oldDelegate.camera.origin != camera.origin ||
      oldDelegate.camera.zoom != camera.zoom;
}
