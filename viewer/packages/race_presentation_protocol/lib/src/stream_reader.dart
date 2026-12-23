import 'dart:collection';
import 'dart:convert';
import 'dart:typed_data';

import 'frame_decoder.dart';
import 'frame_parser.dart';
import 'frames.dart';
import 'recording_view.dart';

/// Whether a snapshot may carry hidden values for [crewId]: every crew in
/// debug scope, crews the player drives in player scope.
bool hiddenValuesShown(PresentationBegin begin, String crewId) =>
    switch (begin.scope) {
      Scope.debug => true,
      Scope.public => false,
      Scope.player => begin.crews.any(
        (c) => c.crewId == crewId && c.controlMode == ControlMode.playerDriver,
      ),
    };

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
  int? _lastTick;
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
      final object = decodeFrameObject(line);
      final kind = frameKind(object);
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
      if (_begin != null && kind == 'begin') {
        throw const ProtocolException(
          ProtocolErrorCode.invalidOrder,
          'kind',
          'second begin',
        );
      }
      return _accept(parseFrameObject(object));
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
        final lastTick = _lastTick;
        if (lastTick != null && frame.tick < lastTick) {
          throw ProtocolException(
            ProtocolErrorCode.invalidOrder,
            'tick',
            'snapshot tick ${frame.tick} is before the last tick $lastTick',
          );
        }
        _checkCrews(begin, frame);
        _lastRevision = frame.revision;
        _lastTick = frame.tick;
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
      final lanes = begin.track.laneCount ?? 32;
      for (final (field, value) in [
        ('lane', crew.lane),
        ('targetLane', crew.targetLane),
      ]) {
        if (value != null && value >= lanes) {
          throw ProtocolException(
            ProtocolErrorCode.invalidFrame,
            'crews[$i].$field',
            'must be less than track.laneCount',
          );
        }
      }
      if (crew.lap > begin.track.laps) {
        throw ProtocolException(
          ProtocolErrorCode.invalidFrame,
          'crews[$i].lap',
          'must not exceed track.laps',
        );
      }
      if (!sections.contains(crew.sectionId)) {
        throw ProtocolException(
          ProtocolErrorCode.invalidFrame,
          'crews[$i].sectionId',
          'section not in track',
        );
      }
      if (crew.debug != null && !hiddenValuesShown(begin, crew.crewId)) {
        throw ProtocolException(
          ProtocolErrorCode.invalidFrame,
          'crews[$i].debug',
          begin.scope == Scope.player
              ? 'hidden values only for player crews in player scope'
              : 'debug values only in debug scope',
        );
      }
    }
  }
}

/// A whole stream read into memory, for file replay.
final class PresentationRecording implements RecordingView {
  PresentationRecording._(RecordingBuilder builder)
    : begin = builder.begin,
      snapshots = List.unmodifiable(builder.snapshots),
      effects = List.unmodifiable(builder.effects),
      end = builder.end,
      dropped = builder.dropped,
      error = builder.error,
      truncated = builder.truncated,
      trimmed = builder.trimmed,
      _lines = List.unmodifiable(builder.streamLines());

  /// Reads a whole file's bytes the same way a live stream is read: through
  /// [FrameLineDecoder] (1 MiB frame limit, `\r\n`, a leading UTF-8 BOM) and
  /// [PresentationStreamReader]. A file cut after a whole line, or in the
  /// middle of its last line, is [truncated], not an error.
  factory PresentationRecording.fromBytes(List<int> bytes) {
    final builder = RecordingBuilder()
      ..addBytes(bytes)
      ..finish();
    return PresentationRecording._(builder);
  }

  /// Reads text already split into lines, for tests and tools.
  factory PresentationRecording.fromLines(Iterable<String> lines) {
    final builder = RecordingBuilder();
    for (final line in lines) {
      if (!builder.addLine(line)) break;
    }
    builder.finish();
    return PresentationRecording._(builder);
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
  final bool truncated;
  @override
  final int trimmed;
  final List<String> _lines;
  @override
  List<String> streamLines() => _lines;
  bool get ok => error == null && begin != null;
}

/// Shared reading of race-presentation/1 bytes for files and live streams.
///
/// Bytes go through [FrameLineDecoder], lines through
/// [PresentationStreamReader]. The first error stops reading; frames read
/// before it stay.
final class RecordingBuilder {
  /// [memoryLimitBytes]: once the frames kept are estimated to take more
  /// memory than this, the oldest snapshots and effects are let go until they
  /// take 90% of it (the newest snapshot always stays). Null keeps everything.
  RecordingBuilder({this.memoryLimitBytes});

  final int? memoryLimitBytes;

  /// Estimated memory per character of stream kept: the line itself and the
  /// frame parsed from it. Measured on the demo race stream in an AOT build
  /// (2026-12-22): about 4.8 bytes of resident memory per stream byte.
  static const memoryPerStreamByte = 5;

  final _decoder = FrameLineDecoder();
  final _reader = PresentationStreamReader();
  final snapshots = <PresentationSnapshot>[];
  final effects = <PresentationEffect>[];
  PresentationEnd? end;
  ProtocolException? error;
  int dropped = 0;

  /// Snapshots and effects let go to stay under [memoryLimitBytes].
  int trimmed = 0;

  /// Characters (with one newline each) of the snapshot and effect lines
  /// kept; the same as their bytes for the ASCII text the host writes.
  int keptBytes = 0;
  int get estimatedMemoryBytes => keptBytes * memoryPerStreamByte;
  String? _beginLine;
  String? _endLine;
  final _kept = ListQueue<(bool, String, int)>(); // snapshot?, line, bytes
  bool _started = false;
  bool _finished = false;

  PresentationBegin? get begin => _reader.begin;

  /// More lines are accepted: no error yet and [finish] not called.
  bool get open => error == null && !_finished;

  /// The source closed without an end frame and without an error.
  bool get truncated => _finished && end == null && error == null;

  /// Adds the next chunk of the byte stream.
  void addBytes(List<int> chunk) {
    if (!open || chunk.isEmpty) return;
    var bytes = chunk is Uint8List ? chunk : Uint8List.fromList(chunk);
    if (!_started) {
      _started = true;
      if (bytes.length >= 3 &&
          bytes[0] == 0xEF &&
          bytes[1] == 0xBB &&
          bytes[2] == 0xBF) {
        bytes = Uint8List.sublistView(bytes, 3);
      }
    }
    try {
      _decoder.addChunk(bytes, onLine: _line);
    } on FrameTooLargeException catch (failure) {
      fail(
        ProtocolException(
          ProtocolErrorCode.frameTooLarge,
          '',
          failure.toString(),
        ),
      );
    } on FormatException catch (failure) {
      fail(
        ProtocolException(
          ProtocolErrorCode.malformedFrame,
          '',
          failure.message,
        ),
      );
    } on ProtocolException catch (failure) {
      fail(failure);
    }
  }

  /// Adds one whole line. Returns false once reading has stopped.
  bool addLine(String line) {
    if (!open) return false;
    try {
      _line(line);
    } on ProtocolException catch (failure) {
      fail(failure);
    }
    return open;
  }

  /// The source closed. A last line without `\n` is read when it is a whole
  /// frame. One that does not parse is taken as cut by the closing source and
  /// only marks the recording truncated; after `end`, though, anything but
  /// blanks is an order error, as it would be with a newline.
  void finish() {
    if (_finished) return;
    if (error == null && _decoder.bufferedBytes > 0) {
      final rest = _decoder.takeRest();
      String? text;
      try {
        text = utf8.decode(rest);
      } on FormatException {
        text = null; // Cut inside a UTF-8 sequence.
      }
      try {
        if (text != null) {
          _line(text);
        } else if (end != null) {
          throw _afterEnd;
        }
      } on ProtocolException catch (failure) {
        if (failure.code != ProtocolErrorCode.malformedFrame || end != null) {
          fail(failure);
        }
      }
    }
    _finished = true;
  }

  static const _afterEnd = ProtocolException(
    ProtocolErrorCode.invalidOrder,
    'kind',
    'data after end',
  );

  void fail(ProtocolException failure) {
    error ??= failure;
    _reader.fail(failure);
  }

  void _line(String line) {
    // Blank lines carry nothing and are skipped anywhere (contract,
    // Transport); any other line after end is an order error.
    if (line.trim().isEmpty) return;
    if (end != null) throw _afterEnd;
    switch (_reader.readLine(line)) {
      case FrameAccepted(frame: final PresentationSnapshot frame):
        snapshots.add(frame);
        _keep(true, line);
      case FrameAccepted(frame: final PresentationEffect frame):
        effects.add(frame);
        _keep(false, line);
      case FrameAccepted(frame: final PresentationEnd frame):
        end = frame;
        _endLine = line;
      case FrameAccepted(frame: PresentationBegin()):
        _beginLine = line;
      case FrameDropped():
        dropped++;
    }
  }

  void _keep(bool snapshot, String line) {
    final bytes = line.length + 1;
    _kept.add((snapshot, line, bytes));
    keptBytes += bytes;
    final limit = memoryLimitBytes;
    if (limit == null || estimatedMemoryBytes <= limit) return;
    final target = limit * 9 ~/ 10;
    var snapshotsGone = 0, effectsGone = 0;
    while (_kept.isNotEmpty && estimatedMemoryBytes > target) {
      final (isSnapshot, _, size) = _kept.first;
      if (isSnapshot && snapshots.length - snapshotsGone <= 1) break;
      _kept.removeFirst();
      keptBytes -= size;
      if (isSnapshot) {
        snapshotsGone++;
      } else {
        effectsGone++;
      }
    }
    // Still over: only the newest snapshot is left in front, so let go of the
    // effects that came after it (a stream sending effects alone).
    if (estimatedMemoryBytes > target && _kept.isNotEmpty && _kept.first.$1) {
      final newest = _kept.removeFirst();
      while (_kept.isNotEmpty &&
          !_kept.first.$1 &&
          estimatedMemoryBytes > target) {
        keptBytes -= _kept.removeFirst().$3;
        effectsGone++;
      }
      _kept.addFirst(newest);
    }
    snapshots.removeRange(0, snapshotsGone);
    effects.removeRange(0, effectsGone);
    trimmed += snapshotsGone + effectsGone;
  }

  /// The frames kept as stream lines (see [RecordingView.streamLines]).
  List<String> streamLines() => [
    ?_beginLine,
    for (final (_, line, _) in _kept) line,
    ?_endLine,
  ];
}
