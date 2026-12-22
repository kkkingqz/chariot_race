import 'dart:async';
import 'dart:convert';
import 'dart:io';

import 'package:flutter_test/flutter_test.dart';
import 'package:race_presentation_protocol/race_presentation_protocol.dart';
import 'package:race_vector_prepare/race_vector_prepare.dart';
import 'package:race_viewer/player/player_controller.dart';

import 'test_support.dart';

void main() {
  final demo = loadDemo();

  PlayerController player() =>
      PlayerController(demo, VectorContent(glyphs: loadArenaFromDesign()));

  test('starts paused at the first snapshot', () {
    final p = player();
    expect(p.playing, isFalse);
    expect(p.tick, 0);
    expect(p.index, 0);
  });

  test('plays in race time at the chosen speed and stops at the end', () {
    final p = player()..play();
    p.advance(const Duration(seconds: 1)); // 10 ticks of 100 ms.
    expect(p.tick, closeTo(10, 1e-9));
    p.speed = 4;
    p.advance(const Duration(seconds: 1));
    expect(p.tick, closeTo(50, 1e-9));
    p.advance(const Duration(minutes: 5));
    expect(p.tick, p.lastTick);
    expect(p.playing, isFalse);
  });

  test('steps between snapshots and seeks', () {
    final p = player();
    p.step(1);
    expect(p.tick, demo.snapshots[1].tick);
    p.seek(7);
    expect(p.index, 1); // Snapshot at tick 5.
    p.step(-1);
    expect(p.tick, demo.snapshots[1].tick);
    p.step(-1);
    expect(p.tick, 0);
  });

  test('frame between snapshots is interpolated for the eye only', () {
    final p = player()..seek(7.5);
    final frame = p.frame;
    expect(frame.revision, demo.snapshots[1].revision);
    expect(p.snapshot, same(demo.snapshots[1]));
  });

  liveTests();

  test('switching theme keeps the position', () {
    final p = player()..seek(100);
    p.content = VectorContent(
      theme: RaceTheme.arenaDark,
      glyphs: p.content.glyphs,
    );
    expect(p.tick, 100);
    expect(p.frame.background, RaceTheme.arenaDark['arena.canvas']);
  });
}

class _Live {
  _Live() : recording = LiveRecording.listen(_source.stream);
  static final _lines = File(goldenStream).readAsLinesSync();
  static late StreamController<List<int>> _source;
  final LiveRecording recording;
  int _next = 0;

  static _Live start() {
    _source = StreamController<List<int>>();
    return _Live();
  }

  /// Sends the next [count] lines of the golden stream.
  Future<void> send(int count) async {
    final end = (_next + count).clamp(0, _lines.length);
    _source.add(utf8.encode('${_lines.sublist(_next, end).join('\n')}\n'));
    _next = end;
    await Future<void>.delayed(Duration.zero);
  }

  Future<void> close() async {
    await _source.close();
    await Future<void>.delayed(Duration.zero);
  }
}

void liveTests() {
  group('live', () {
    test(
      'playback waits behind the newest snapshot and resumes as frames arrive',
      () async {
        final live = _Live.start();
        await live.send(4); // begin, two snapshots (ticks 0, 5), one effect.
        final p = PlayerController(live.recording, const VectorContent())
          ..play();
        expect(p.live, isTrue);
        p.advance(const Duration(seconds: 5));
        expect(
          p.tick,
          0,
          reason: 'newest tick 5 minus one second of lag is below the start',
        );
        await live.send(30);
        p.recordingChanged();
        final playable = p.playableTick;
        expect(playable, p.lastTick - 10);
        p.advance(const Duration(seconds: 60));
        expect(p.tick, playable);
        expect(
          p.playing,
          isTrue,
          reason: 'waiting at the live edge is not the end',
        );
        await live.close();
        expect(p.live, isFalse);
        p.advance(const Duration(seconds: 60));
        expect(p.tick, p.lastTick);
        expect(p.playing, isFalse);
      },
    );

    test('goLive jumps to the newest playable position', () async {
      final live = _Live.start();
      await live.send(60);
      final p = PlayerController(live.recording, const VectorContent());
      p.goLive();
      expect(p.tick, p.playableTick);
      expect(p.atEdge, isTrue);
      expect(p.playing, isTrue);
      expect(p.followingLive, isTrue);
      await live.send(1); // one more snapshot, five ticks on.
      p.recordingChanged();
      expect(
        p.followingLive,
        isTrue,
        reason: 'a new snapshot moves the edge but playback still follows it',
      );
      p.pause();
      expect(p.followingLive, isFalse);
      p.seek(p.firstTick.toDouble());
      p.play();
      expect(p.followingLive, isFalse);
      await live.close();
    });
  });
}
