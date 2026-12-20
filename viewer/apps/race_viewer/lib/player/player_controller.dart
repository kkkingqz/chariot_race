import 'package:flutter/foundation.dart';
import 'package:race_prepared_frame/race_prepared_frame.dart';
import 'package:race_presentation_protocol/race_presentation_protocol.dart';
import 'package:race_vector_prepare/race_vector_prepare.dart';

/// Plays a recorded race-presentation/1 stream. Glue between the protocol,
/// Prepare and the painter: it owns playback time only, never race state.
///
/// Time runs in logical ticks of the recording. Between two snapshots the
/// picture is interpolated for the eye; the snapshot data is unchanged.
class PlayerController extends ChangeNotifier {
  PlayerController(this.recording, VectorContent content)
    : _content = content,
      _preparer = RacePreparer(recording.begin!, content) {
    if (recording.snapshots.isEmpty) {
      throw ArgumentError('recording has no snapshots');
    }
    _tick = recording.snapshots.first.tick.toDouble();
  }

  final PresentationRecording recording;
  VectorContent _content;
  RacePreparer _preparer;
  double _tick = 0;
  bool _playing = false;
  double _speed = 1;

  List<PresentationSnapshot> get snapshots => recording.snapshots;
  PresentationBegin get begin => recording.begin!;
  VectorContent get content => _content;
  bool get playing => _playing;
  double get speed => _speed;

  /// Current playback position in logical ticks.
  double get tick => _tick;
  int get firstTick => snapshots.first.tick;
  int get lastTick => snapshots.last.tick;

  /// Seconds of race time at the current position.
  double get seconds => _tick * begin.tickDurationUs / 1e6;

  /// Index of the last snapshot at or before the current tick.
  int get index {
    var low = 0, high = snapshots.length - 1;
    while (low < high) {
      final mid = (low + high + 1) ~/ 2;
      if (snapshots[mid].tick <= _tick) {
        low = mid;
      } else {
        high = mid - 1;
      }
    }
    return low;
  }

  PresentationSnapshot get snapshot => snapshots[index];

  bool get atEnd => _tick >= lastTick;

  /// Changes theme or glyphs; the static layers are prepared again.
  set content(VectorContent value) {
    _content = value;
    _preparer = RacePreparer(begin, value);
    notifyListeners();
  }

  PreparedFrame get frame {
    final i = index;
    final a = snapshots[i];
    final visible = i + 1 < snapshots.length
        ? interpolateSnapshots(
            a,
            snapshots[i + 1],
            (_tick - a.tick) / (snapshots[i + 1].tick - a.tick),
          )
        : a;
    return _preparer.prepare(
      visible,
      effects: recording.effects.where((e) => e.tick <= _tick),
    );
  }

  void play() {
    if (atEnd) _tick = firstTick.toDouble();
    _playing = true;
    notifyListeners();
  }

  void pause() {
    _playing = false;
    notifyListeners();
  }

  void togglePlay() => _playing ? pause() : play();

  set speed(double value) {
    _speed = value;
    notifyListeners();
  }

  /// Moves playback by wall-clock [elapsed] at the current speed.
  void advance(Duration elapsed) {
    if (!_playing) return;
    final ticks = elapsed.inMicroseconds * _speed / begin.tickDurationUs;
    _tick = (_tick + ticks).clamp(firstTick.toDouble(), lastTick.toDouble());
    if (atEnd) _playing = false;
    notifyListeners();
  }

  /// Jumps to the next or previous snapshot.
  void step(int direction) {
    _playing = false;
    final i = index;
    final atSnapshot = snapshots[i].tick == _tick;
    final target = direction > 0 ? i + 1 : (atSnapshot ? i - 1 : i);
    _tick = snapshots[target.clamp(0, snapshots.length - 1)].tick.toDouble();
    notifyListeners();
  }

  void seek(double tick) {
    _tick = tick.clamp(firstTick.toDouble(), lastTick.toDouble());
    notifyListeners();
  }
}
