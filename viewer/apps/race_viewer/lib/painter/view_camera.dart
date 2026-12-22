// Camera adapted from wspinger apps/wspinger_app/lib/map/map_camera.dart
// (copied with the owner's permission, 2026-12-20): same formula
// screen = (world - origin) * zoom, same wheel step; plus fit-to-bounds.
import 'dart:math' as math;
import 'dart:ui';

import 'package:race_prepared_frame/race_prepared_frame.dart' as frame;

class ViewCamera {
  const ViewCamera({this.origin = Offset.zero, this.zoom = 1});

  /// Fits [bounds] into [viewport] with a small margin.
  factory ViewCamera.fit(frame.Bounds bounds, Size viewport) {
    if (viewport.isEmpty || bounds.width <= 0 || bounds.height <= 0) {
      return const ViewCamera();
    }
    final zoom =
        math.min(
          viewport.width / bounds.width,
          viewport.height / bounds.height,
        ) *
        0.95;
    final center = Offset(
      (bounds.left + bounds.right) / 2,
      (bounds.top + bounds.bottom) / 2,
    );
    return ViewCamera(
      origin: center - viewport.center(Offset.zero) / zoom,
      zoom: zoom,
    );
  }

  final Offset origin;

  /// Logical pixels per world metre.
  final double zoom;

  static const minZoom = 0.5;
  static const maxZoom = 200.0;

  Offset worldAt(Offset logical) => origin + logical / zoom;
  Offset screenAt(Offset world) => (world - origin) * zoom;

  ViewCamera zoomAt(Offset anchor, double factor) {
    final nextZoom = (zoom * factor).clamp(minZoom, maxZoom);
    return ViewCamera(
      origin: worldAt(anchor) - anchor / nextZoom,
      zoom: nextZoom,
    );
  }

  ViewCamera panBy(Offset delta) =>
      ViewCamera(origin: origin - delta / zoom, zoom: zoom);

  /// Wheel step as in wspinger: exp(-dy / 240).
  ViewCamera zoomFromWheel(Offset point, double dy) =>
      zoomAt(point, math.exp(-dy / 240));
}
