// Adapted from wspinger: packages/wspinger_ipc/lib/src/frame_decoder.dart
// (copied with the owner's permission, 2026-12-20). Renamed and given the
// race-presentation/1 frame limit; the algorithm is unchanged.
import 'dart:convert';
import 'dart:typed_data';

/// Frame length limit of race-presentation/1: 1 MiB of UTF-8 without the line end.
const int defaultMaxFrameBytes = 1024 * 1024;

/// An incoming frame is longer than the limit (`frame_too_large`).
///
/// The frame content is not included in the exception.
final class FrameTooLargeException implements Exception {
  const FrameTooLargeException({
    required this.maxFrameBytes,
    required this.observedBytes,
  });

  final int maxFrameBytes;
  final int observedBytes;

  @override
  String toString() =>
      'FrameTooLargeException: frame exceeded $maxFrameBytes bytes '
      '(received at least $observedBytes bytes)';
}

/// Linear streaming decoder of frames separated by `\n` (with optional `\r`).
///
/// - O(N) in frame length: each chunk is scanned once;
/// - a frame longer than [maxFrameBytes] is not accumulated: the exception is
///   thrown as soon as the limit is passed, even before `\n` arrives.
final class FrameLineDecoder {
  FrameLineDecoder({this.maxFrameBytes = defaultMaxFrameBytes}) {
    if (maxFrameBytes <= 0) {
      throw ArgumentError.value(
        maxFrameBytes,
        'maxFrameBytes',
        'Frame length limit must be positive',
      );
    }
  }

  final int maxFrameBytes;
  final BytesBuilder _builder = BytesBuilder();
  int _bufferedBytes = 0;
  int _lastByte = -1;

  /// Bytes of the unfinished frame held in the buffer.
  int get bufferedBytes => _bufferedBytes;

  /// Handles the next chunk of bytes and passes every finished line to [onLine].
  ///
  /// Past [maxFrameBytes] it clears the buffer and throws
  /// [FrameTooLargeException]. On invalid UTF-8 it clears the buffer and throws
  /// [FormatException].
  void addChunk(Uint8List chunk, {required void Function(String line) onLine}) {
    var start = 0;
    final length = chunk.length;

    while (start < length) {
      var nl = -1;
      for (var i = start; i < length; i++) {
        if (chunk[i] == 0x0A) {
          nl = i;
          break;
        }
      }

      if (nl != -1) {
        final sliceLen = nl - start;
        final endsWithCr = sliceLen > 0
            ? chunk[nl - 1] == 0x0D
            : (_bufferedBytes > 0 && _lastByte == 0x0D);
        final payloadLen = _bufferedBytes + sliceLen - (endsWithCr ? 1 : 0);

        if (payloadLen > maxFrameBytes) {
          reset();
          throw FrameTooLargeException(
            maxFrameBytes: maxFrameBytes,
            observedBytes: payloadLen,
          );
        }

        final Uint8List lineBytes;
        if (_bufferedBytes == 0) {
          final end = endsWithCr ? nl - 1 : nl;
          lineBytes = Uint8List.sublistView(chunk, start, end);
        } else {
          if (sliceLen > 0) {
            _builder.add(Uint8List.sublistView(chunk, start, nl));
          }
          final assembled = _builder.takeBytes();
          _bufferedBytes = 0;
          _lastByte = -1;
          lineBytes = endsWithCr
              ? Uint8List.sublistView(assembled, 0, assembled.length - 1)
              : assembled;
        }

        final String line;
        try {
          line = utf8.decode(lineBytes);
        } on FormatException {
          reset();
          rethrow;
        }
        onLine(line);
        start = nl + 1;
      } else {
        final remaining = length - start;
        final nextBuffered = _bufferedBytes + remaining;
        final last = chunk[length - 1];
        // Allow exactly maxFrameBytes + 1 bytes only when the last byte is CR
        // (0x0D), which the next chunk may follow with LF (0x0A).
        if (nextBuffered > maxFrameBytes + 1 ||
            (nextBuffered == maxFrameBytes + 1 && last != 0x0D)) {
          reset();
          throw FrameTooLargeException(
            maxFrameBytes: maxFrameBytes,
            observedBytes: nextBuffered,
          );
        }

        _builder.add(
          start == 0 ? chunk : Uint8List.sublistView(chunk, start, length),
        );
        _bufferedBytes = nextBuffered;
        _lastByte = last;
        break;
      }
    }
  }

  /// Takes the bytes of the unfinished last line (without a trailing `\r`)
  /// and clears the buffer. Used when the source closes.
  Uint8List takeRest() {
    final rest = _builder.takeBytes();
    final withoutCr = rest.isNotEmpty && rest.last == 0x0D
        ? Uint8List.sublistView(rest, 0, rest.length - 1)
        : rest;
    _bufferedBytes = 0;
    _lastByte = -1;
    return withoutCr;
  }

  /// Drops the buffered unfinished frame.
  void reset() {
    _builder.clear();
    _bufferedBytes = 0;
    _lastByte = -1;
  }
}
