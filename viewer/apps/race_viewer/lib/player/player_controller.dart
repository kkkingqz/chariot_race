import 'package:flutter/foundation.dart';
import 'package:race_prepared_frame/race_prepared_frame.dart';
import 'package:race_presentation_protocol/race_presentation_protocol.dart';
import 'package:race_vector_prepare/race_vector_prepare.dart';

/// Plays a recorded race-presentation/1 stream. Glue between the protocol,
/// Prepare and the painter: it owns playback time only, never race state.
///
/// Time runs in logical ticks of the recording. Between two snapshots the
/// picture is interpolated for the eye; the snapshot data is unchanged.
///
/// A live recording keeps growing. While it is live, playback stays at least
/// [liveLagSeconds] behind the newest snapshot so the next one is already
/// there to interpolate towards; once the stream ends, playback runs to the end.
/// The game window (G4) passes a lag of 0: a step's snapshots all arrive
/// before playback starts on them, so it can run up to the newest one.
class PlayerController extends ChangeNotifier {
  PlayerController(
    this.recording,
    VectorContent content, {
    this.liveLagSeconds = defaultLiveLagSeconds,
  }) : _content = content,
       _preparer = RacePreparer(recording.begin!, content) {
    if (recording.snapshots.isEmpty) {
      throw ArgumentError('recording has no snapshots');
    }
    _tick = recording.snapshots.first.tick.toDouble();
  }

  static const defaultLiveLagSeconds = 1.0;

  /// How far behind the newest snapshot a live recording is played.
  final double liveLagSeconds;

  final RecordingView recording;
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

  bool get live => recording.live;

  /// Newest position playback may show now.
  double get playableTick {
    if (!live) return lastTick.toDouble();
    return (lastTick - _lagTicks).clamp(
      firstTick.toDouble(),
      lastTick.toDouble(),
    );
  }

  double get _lagTicks => liveLagSeconds * 1e6 / begin.tickDurationUs;

  /// Playback is at the newest position it may show.
  bool get atEdge => _tick >= playableTick;

  /// Playing a live recording close to its edge. The edge moves in steps as
  /// snapshots arrive, so playback within one more lag of it still counts.
  bool get followingLive =>
      live && _playing && _tick >= playableTick - _lagTicks;

  bool get atEnd => !live && _tick >= lastTick;

  /// Tells listeners that the recording grew. Playback position is kept.
  void recordingChanged() {
    // The oldest frames of a live recording may have been let go.
    if (_tick < firstTick) _tick = firstTick.toDouble();
    notifyListeners();
  }

  /// Jumps to the newest playable position and plays on from there.
  void goLive() {
    _tick = playableTick;
    _playing = true;
    notifyListeners();
  }

  /// Changes theme or glyphs; the static layers are prepared again.
  set content(VectorContent value) {
    _content = value;
    _preparer = RacePreparer(begin, value);
    notifyListeners();
  }

  PreparedFrame? _frame;
  (double, int, int, int, RacePreparer)? _frameKey;

  /// The prepared frame at the playback position. Prepared once per position,
  /// recording size and content, not on every build.
  PreparedFrame get frame {
    final key = (
      _tick,
      snapshots.length,
      recording.effects.length,
      recording.trimmed,
      _preparer,
    );
    final cached = _frame;
    if (cached != null && key == _frameKey) return cached;
    final i = index;
    final a = snapshots[i];
    final span = i + 1 < snapshots.length ? snapshots[i + 1].tick - a.tick : 0;
    // Snapshots on the same tick have nothing to interpolate.
    final visible = span > 0
        ? interpolateSnapshots(a, snapshots[i + 1], (_tick - a.tick) / span)
        : a;
    final frame = _preparer.prepare(
      visible,
      effects: recording.effects.where((e) => e.tick <= _tick),
      atTick: _tick,
    );
    _frame = frame;
    _frameKey = key;
    return frame;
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
    final limit = playableTick;
    // Waiting at the live edge is not the end: keep playing as frames arrive.
    _tick = _tick >= limit
        ? _tick
        : (_tick + ticks).clamp(firstTick.toDouble(), limit);
    if (atEnd) _playing = false;
    notifyListeners();
  }

  /// Jumps to the next or previous snapshot.
  void step(int direction) {
    _playing = false;
    final i = index;
    final atSnapshot = snapshots[i].tick == _tick;
    final target = direction > 0 ? i + 1 : (atSnapshot ? i - 1 : i);
    final next = snapshots[target.clamp(0, snapshots.length - 1)].tick
        .toDouble();
    _tick = next.clamp(firstTick.toDouble(), playableTick);
    notifyListeners();
  }

  void seek(double tick) {
    _tick = tick.clamp(firstTick.toDouble(), playableTick);
    notifyListeners();
  }
}
