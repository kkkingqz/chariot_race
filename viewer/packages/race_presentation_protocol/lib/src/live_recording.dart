import 'dart:async';
import 'dart:collection';
import 'dart:typed_data';

import 'frame_decoder.dart';
import 'frame_parser.dart';
import 'frames.dart';
import 'recording_view.dart';
import 'stream_reader.dart';

/// A stream read as its bytes arrive (stage V5: live showing).
///
/// Feeds chunks through [FrameLineDecoder] and [PresentationStreamReader];
/// listeners are told after every chunk that changed something. The first
/// error stops reading; frames already read stay available.
final class LiveRecording implements RecordingView {
  LiveRecording._();

  /// Starts reading [bytes]. Cancel with [close] when the viewer goes away;
  /// that only stops reading, it never touches the race (ADR-0005).
  factory LiveRecording.listen(Stream<List<int>> bytes) {
    final recording = LiveRecording._();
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

  final _decoder = FrameLineDecoder();
  final _reader = PresentationStreamReader();
  final _snapshots = <PresentationSnapshot>[];
  final _effects = <PresentationEffect>[];
  final _listeners = <void Function()>[];
  StreamSubscription<List<int>>? _subscription;
  PresentationEnd? _end;
  ProtocolException? _error;
  int _dropped = 0;
  bool _sourceClosed = false;

  @override
  PresentationBegin? get begin => _reader.begin;
  @override
  List<PresentationSnapshot> get snapshots => UnmodifiableListView(_snapshots);
  @override
  List<PresentationEffect> get effects => UnmodifiableListView(_effects);
  @override
  PresentationEnd? get end => _end;
  @override
  int get dropped => _dropped;
  @override
  ProtocolException? get error => _error;
  @override
  bool get live => _end == null && _error == null && !_sourceClosed;
  @override
  bool get truncated => _sourceClosed && _end == null && _error == null;

  void addListener(void Function() listener) => _listeners.add(listener);
  void removeListener(void Function() listener) => _listeners.remove(listener);

  /// Stops reading. Safe to call more than once.
  Future<void> close() async {
    _sourceClosed = true;
    await _subscription?.cancel();
    _subscription = null;
  }

  void _addChunk(List<int> chunk) {
    if (!live) return;
    try {
      _decoder.addChunk(
        chunk is Uint8List ? chunk : Uint8List.fromList(chunk),
        onLine: _addLine,
      );
    } on FrameTooLargeException catch (error) {
      _fail(
        ProtocolException(
          ProtocolErrorCode.frameTooLarge,
          '',
          error.toString(),
        ),
      );
    } on FormatException catch (error) {
      _fail(
        ProtocolException(ProtocolErrorCode.malformedFrame, '', error.message),
      );
    } on ProtocolException catch (error) {
      _fail(error);
    }
    _notify();
  }

  void _addLine(String line) {
    if (_end != null && line.isEmpty) return;
    switch (_reader.readLine(line)) {
      case FrameAccepted(frame: final PresentationSnapshot frame):
        _snapshots.add(frame);
      case FrameAccepted(frame: final PresentationEffect frame):
        _effects.add(frame);
      case FrameAccepted(frame: final PresentationEnd frame):
        _end = frame;
      case FrameAccepted():
        break;
      case FrameDropped():
        _dropped++;
    }
  }

  void _fail(ProtocolException error) {
    _error ??= error;
    _reader.fail(error);
    unawaited(_subscription?.cancel());
    _notify();
  }

  void _sourceDone() {
    _sourceClosed = true;
    _notify();
  }

  void _notify() {
    for (final listener in List.of(_listeners)) {
      listener();
    }
  }
}
