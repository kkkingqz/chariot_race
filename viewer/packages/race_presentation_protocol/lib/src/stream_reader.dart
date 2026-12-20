import 'frame_parser.dart';
import 'frames.dart';
import 'recording_view.dart';

/// Why the reader set a well-formed frame aside without an error.
enum DropReason {
  /// Snapshot revision not greater than the last accepted one.
  staleRevision,

  /// Effect sequence not greater than the last accepted one.
  staleSequence,

  /// Effect names a crew that is not in begin.
  unknownCrew,
}

sealed class ReadEvent {
  const ReadEvent();
}

final class FrameAccepted extends ReadEvent {
  const FrameAccepted(this.frame);
  final PresentationFrame frame;
}

final class FrameDropped extends ReadEvent {
  const FrameDropped(this.frame, this.reason);
  final PresentationFrame frame;
  final DropReason reason;
}

/// Applies the ordering rules of race-presentation/1 to parsed lines.
///
/// The first error is terminal: later lines are refused with the same error.
final class PresentationStreamReader {
  PresentationBegin? _begin;
  bool _ended = false;
  int? _lastRevision;
  int? _lastSequence;
  ProtocolException? _error;

  PresentationBegin? get begin => _begin;
  bool get ended => _ended;
  ProtocolException? get error => _error;

  /// Parses and checks one line. Throws [ProtocolException] on the first error.
  ReadEvent readLine(String line) {
    final error = _error;
    if (error != null) throw error;
    try {
      // Ordering first: a stream that does not start with begin, or goes on
      // after end, is an order error whatever the shape of the line.
      final kind = peekKind(line);
      if (_ended && kind != null) {
        throw const ProtocolException(
          ProtocolErrorCode.invalidOrder,
          'kind',
          'frame after end',
        );
      }
      if (_begin == null && kind != null && kind != 'begin') {
        throw const ProtocolException(
          ProtocolErrorCode.missingBegin,
          'kind',
          'the first frame must be begin',
        );
      }
      return _accept(parseFrame(line));
    } on ProtocolException catch (failure) {
      _error = failure;
      rethrow;
    }
  }

  /// Records a decoder error (for example frame_too_large) as terminal.
  void fail(ProtocolException failure) => _error ??= failure;

  ReadEvent _accept(PresentationFrame frame) {
    final begin = _begin;
    if (_ended) {
      throw const ProtocolException(
        ProtocolErrorCode.invalidOrder,
        'kind',
        'frame after end',
      );
    }
    if (begin == null) {
      if (frame is! PresentationBegin) {
        throw const ProtocolException(
          ProtocolErrorCode.missingBegin,
          'kind',
          'the first frame must be begin',
        );
      }
      _begin = frame;
      return FrameAccepted(frame);
    }
    switch (frame) {
      case PresentationBegin():
        throw const ProtocolException(
          ProtocolErrorCode.invalidOrder,
          'kind',
          'second begin',
        );
      case PresentationSnapshot():
        final last = _lastRevision;
        if (last != null && frame.revision <= last) {
          return FrameDropped(frame, DropReason.staleRevision);
        }
        _checkCrews(begin, frame);
        _lastRevision = frame.revision;
        return FrameAccepted(frame);
      case PresentationEffect():
        final last = _lastSequence;
        if (last != null && frame.sequence <= last) {
          return FrameDropped(frame, DropReason.staleSequence);
        }
        final known = {for (final crew in begin.crews) crew.crewId};
        if (!frame.subjects.every(known.contains)) {
          return FrameDropped(frame, DropReason.unknownCrew);
        }
        _lastSequence = frame.sequence;
        return FrameAccepted(frame);
      case PresentationEnd():
        _ended = true;
        return FrameAccepted(frame);
    }
  }

  static void _checkCrews(PresentationBegin begin, PresentationSnapshot frame) {
    if (frame.crews.length != begin.crews.length) {
      throw const ProtocolException(
        ProtocolErrorCode.invalidFrame,
        'crews',
        'must list every crew of begin exactly once',
      );
    }
    final sections = {for (final s in begin.track.sections) s.sectionId};
    for (var i = 0; i < frame.crews.length; i++) {
      final crew = frame.crews[i];
      if (crew.crewId != begin.crews[i].crewId) {
        throw ProtocolException(
          ProtocolErrorCode.invalidFrame,
          'crews[$i].crewId',
          'must match begin crew order',
        );
      }
      if (!sections.contains(crew.sectionId)) {
        throw ProtocolException(
          ProtocolErrorCode.invalidFrame,
          'crews[$i].sectionId',
          'section not in track',
        );
      }
      if (crew.debug != null && begin.scope != Scope.debug) {
        throw ProtocolException(
          ProtocolErrorCode.invalidFrame,
          'crews[$i].debug',
          'debug values only in debug scope',
        );
      }
    }
  }
}

/// A whole stream read into memory, for file replay.
final class PresentationRecording implements RecordingView {
  PresentationRecording._({
    required this.begin,
    required this.snapshots,
    required this.effects,
    required this.end,
    required this.dropped,
    required this.error,
  });

  /// Reads lines until the end frame or the first error. A missing end frame
  /// leaves [end] null and [truncated] true.
  factory PresentationRecording.fromLines(Iterable<String> lines) {
    final reader = PresentationStreamReader();
    final snapshots = <PresentationSnapshot>[];
    final effects = <PresentationEffect>[];
    PresentationEnd? end;
    var dropped = 0;
    ProtocolException? error;
    for (final line in lines) {
      if (end != null && line.isEmpty) continue; // Trailing newline.
      try {
        switch (reader.readLine(line)) {
          case FrameAccepted(frame: final PresentationSnapshot frame):
            snapshots.add(frame);
          case FrameAccepted(frame: final PresentationEffect frame):
            effects.add(frame);
          case FrameAccepted(frame: final PresentationEnd frame):
            end = frame;
          case FrameAccepted():
            break;
          case FrameDropped():
            dropped++;
        }
      } on ProtocolException catch (failure) {
        error = failure;
        break;
      }
    }
    return PresentationRecording._(
      begin: reader.begin,
      snapshots: List.unmodifiable(snapshots),
      effects: List.unmodifiable(effects),
      end: end,
      dropped: dropped,
      error: error,
    );
  }

  @override
  final PresentationBegin? begin;
  @override
  final List<PresentationSnapshot> snapshots;
  @override
  final List<PresentationEffect> effects;
  @override
  final PresentationEnd? end;

  /// Well-formed frames set aside (stale revision or sequence, unknown crew).
  @override
  final int dropped;
  @override
  final ProtocolException? error;

  /// A recording read to its last line never grows.
  @override
  bool get live => false;

  @override
  bool get truncated => error == null && end == null;
  bool get ok => error == null && begin != null;
}
