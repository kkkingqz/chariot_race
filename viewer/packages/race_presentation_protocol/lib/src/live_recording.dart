import 'dart:async';
import 'dart:collection';

import 'frame_parser.dart';
import 'frames.dart';
import 'recording_view.dart';
import 'stream_reader.dart';

/// A stream read as its bytes arrive (stage V5: live showing).
///
/// Uses the same [RecordingBuilder] as file replay; listeners are told after
/// every chunk. The first error stops reading; frames already read stay
/// available.
final class LiveRecording implements RecordingView {
  LiveRecording._(int? memoryLimitBytes)
    : _builder = RecordingBuilder(memoryLimitBytes: memoryLimitBytes);

  /// Starts reading [bytes]. Cancel with [close] when the viewer goes away;
  /// that only stops reading, it never touches the race (ADR-0005).
  ///
  /// [memoryLimitBytes] bounds the memory the frames kept may take: past it
  /// the oldest are let go (see [RecordingBuilder]).
  factory LiveRecording.listen(
    Stream<List<int>> bytes, {
    int? memoryLimitBytes,
  }) {
    final recording = LiveRecording._(memoryLimitBytes);
    recording._subscription = bytes.listen(
      recording._addChunk,
      onError: (Object error) => recording._fail(
        ProtocolException(
          ProtocolErrorCode.malformedFrame,
          '',
          'source error: $error',
        ),
      ),
      onDone: recording._sourceDone,
      cancelOnError: true,
    );
    return recording;
  }

  final RecordingBuilder _builder;
  final _listeners = <void Function()>[];
  StreamSubscription<List<int>>? _subscription;

  @override
  PresentationBegin? get begin => _builder.begin;
  @override
  List<PresentationSnapshot> get snapshots =>
      UnmodifiableListView(_builder.snapshots);
  @override
  List<PresentationEffect> get effects =>
      UnmodifiableListView(_builder.effects);
  @override
  PresentationEnd? get end => _builder.end;
  @override
  int get dropped => _builder.dropped;
  @override
  ProtocolException? get error => _builder.error;
  @override
  bool get live => _builder.open && _builder.end == null;
  @override
  bool get truncated => _builder.truncated;
  @override
  int get trimmed => _builder.trimmed;
  @override
  String toJsonl() => _builder.streamLines().map((line) => '$line\n').join();

  void addListener(void Function() listener) => _listeners.add(listener);
  void removeListener(void Function() listener) => _listeners.remove(listener);

  /// Stops reading. Safe to call more than once.
  Future<void> close() async {
    _builder.finish();
    await _subscription?.cancel();
    _subscription = null;
  }

  void _addChunk(List<int> chunk) {
    // Bytes after end still go to the builder, so a live stream and a file
    // with the same bytes end the same way whatever the chunking.
    if (!_builder.open) return;
    _builder.addBytes(chunk);
    if (_builder.error != null) unawaited(_subscription?.cancel());
    _notify();
  }

  void _fail(ProtocolException error) {
    _builder.fail(error);
    unawaited(_subscription?.cancel());
    _notify();
  }

  void _sourceDone() {
    _builder.finish();
    _notify();
  }

  void _notify() {
    for (final listener in List.of(_listeners)) {
      listener();
    }
  }
}
