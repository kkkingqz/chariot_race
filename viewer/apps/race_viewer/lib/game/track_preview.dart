import 'package:material_ui/material_ui.dart';
import 'package:race_prepared_frame/race_prepared_frame.dart' as frame;
import 'package:race_presentation_protocol/race_presentation_protocol.dart';
import 'package:race_vector_prepare/race_vector_prepare.dart';

import '../painter/prepared_frame_painter.dart';
import '../painter/view_camera.dart';
import 'track_draft.dart';

/// The track being built, drawn as the race map draws it, without crews
/// (H1): the same layout and section looks, so the player sees the track
/// they will race on.
class TrackPreview extends StatelessWidget {
  const TrackPreview({super.key, required this.track, required this.content});

  final TrackDraft track;
  final VectorContent content;

  /// The prepared picture of [track]; null when it cannot be drawn yet
  /// (the track breaks a rule the drawing needs).
  static frame.PreparedFrame? prepare(TrackDraft track, VectorContent content) {
    try {
      final json = track.toJson()..remove('name');
      final begin = parseFrameObject({
        'kind': 'begin',
        'protocol': protocolName,
        'schemaVersion': protocolSchemaVersion,
        'raceId': 'preview',
        'scope': 'public',
        'tickDurationUs': 100000,
        'track': json,
        // The begin frame needs a crew; the snapshot shows none.
        'crews': [
          {
            'crewId': 'preview',
            'driverId': 'preview.driver',
            'horseIds': ['preview.horse'],
            'startLane': 0,
            'controlMode': 'automatic',
          },
        ],
      }) as PresentationBegin;
      final snapshot = parseFrameObject({
        'kind': 'snapshot',
        'revision': 0,
        'tick': 0,
        'status': 'ready',
        'crews': <Object?>[],
      }) as PresentationSnapshot;
      return RacePreparer(begin, content).prepare(snapshot);
    } on Object {
      return null;
    }
  }

  @override
  Widget build(BuildContext context) {
    final prepared = prepare(track, content);
    if (prepared == null) {
      return const Center(child: Text('Трассу пока не нарисовать.'));
    }
    return LayoutBuilder(
      builder: (context, constraints) {
        final size = constraints.biggest;
        return ClipRect(
          child: CustomPaint(
            key: const Key('track-preview'),
            size: size,
            painter: PreparedFramePainter(
              prepared,
              ViewCamera.fit(prepared.bounds, size),
            ),
          ),
        );
      },
    );
  }
}
