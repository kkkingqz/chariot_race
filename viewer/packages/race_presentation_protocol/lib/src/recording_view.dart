import 'frame_parser.dart';
import 'frames.dart';

/// Read-only view of a stream read so far: a finished recording or one that
/// is still arriving.
abstract interface class RecordingView {
  PresentationBegin? get begin;
  List<PresentationSnapshot> get snapshots;
  List<PresentationEffect> get effects;
  PresentationEnd? get end;

  /// Well-formed frames set aside (stale revision or sequence, unknown crew).
  int get dropped;
  ProtocolException? get error;

  /// More frames may still come.
  bool get live;

  /// The source closed without an end frame and without an error.
  bool get truncated;

  /// Snapshots and effects let go from the front to stay under the memory
  /// limit of a live recording (owner, 2026-12-22); 0 for a file.
  int get trimmed;

  /// The frames kept, as the lines of a race-presentation/1 stream (JSONL,
  /// without the newlines): begin, the snapshots and effects in arrival
  /// order, end if it came. For "save to disk". The list is a copy taken now,
  /// so a live recording may go on growing while it is written out; it holds
  /// the same strings, not copies of them.
  List<String> streamLines();
}

/// The whole stream as one string. Meant for tests and small streams: to
/// save a large one, write [RecordingView.streamLines] line by line.
extension RecordingViewText on RecordingView {
  String toJsonl() {
    final out = StringBuffer();
    for (final line in streamLines()) {
      out
        ..write(line)
        ..write('\n');
    }
    return out.toString();
  }
}
