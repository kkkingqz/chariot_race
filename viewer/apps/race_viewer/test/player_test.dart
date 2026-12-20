import 'package:flutter_test/flutter_test.dart';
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
