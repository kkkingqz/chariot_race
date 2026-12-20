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
}
