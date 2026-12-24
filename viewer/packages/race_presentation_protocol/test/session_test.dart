// G3 (ADR-0020): race-session/1 on the window's side — commands, message
// parsing, the session state, the race recording, protocol errors, and a run
// against the real `race-cli serve` when it is built.
import 'dart:async';
import 'dart:convert';
import 'dart:io';

import 'package:race_presentation_protocol/race_presentation_protocol.dart';
import 'package:race_presentation_protocol/race_session.dart';
import 'package:test/test.dart';

const _roster = {
  'kind': 'race-roster',
  'schemaVersion': 1,
  'rosterId': 'roster.test',
  'drivers': [
    {'characterId': 'driver.a', 'name': 'Анна'},
  ],
  'horses': [
    {'characterId': 'horse.a', 'name': 'Ветер'},
  ],
  'chariots': [
    {'chariotId': 'chariot.1', 'name': 'Первая'},
  ],
  'componentTypes': [
    {
      'typeId': 'frame.light',
      'kind': 'frame',
      'name': 'Лёгкий каркас',
      'parameters': {'massKg': 130, 'handling': 1.05},
    },
    {'typeId': 'gear.plain', 'kind': 'running_gear'},
  ],
  'tracks': [
    {
      'trackId': 'track.t',
      'name': 'Овал',
      'laps': 2,
      'laneCount': 4,
      'sections': [
        {
          'sectionId': 'straight.home',
          'kind': 'straight',
          'lengthMeters': 100.0,
          'laneCount': 4,
        },
      ],
    },
  ],
  'raceTypes': [
    {'raceTypeId': 'race.single', 'name': 'Одиночки', 'category': 1},
    {
      'raceTypeId': 'race.biga',
      'name': 'Биги',
      'category': 2,
      'laps': 3,
      'maxCrews': 6,
    },
  ],
  'relationships': <Object?>[],
};

String _hello({int stepTicks = 10}) => jsonEncode({
  'kind': 'session.hello',
  'protocol': 'race-session',
  'schemaVersion': 1,
  'stepTicks': stepTicks,
  'rosterView': 'public',
  'roster': _roster,
});

// Real frames of a race written by race-cli present: begin, then snapshots.
final _raceLines = File('../../../fixtures/presentation/oval_race.jsonl')
    .readAsLinesSync();
final _begin = _raceLines.first;
final _snapshots = [
  for (final line in _raceLines.skip(1))
    if (line.startsWith('{"kind":"snapshot"')) line,
];
String _snapshot(int index) => _snapshots[index];

const _started =
    '{"kind":"session.started","raceId":"r","tickDurationUs":100000,"playerCrews":["crew.a"]}';
const _decision =
    '{"kind":"session.decision","tick":3,"crewId":"crew.a","options":['
    '{"actionId":"accelerate","available":true,"utility":4.5},'
    '{"actionId":"overtake","available":false,"failed":"rival_ahead_close","utility":-1}]}';

/// A session wired to a fake host: [host] writes the host's lines, [sent]
/// holds what the window sent.
final class _Harness {
  _Harness() {
    session = GameSession(output: _output.stream, send: sent.add);
  }
  final _output = StreamController<List<int>>();
  final sent = <String>[];
  late final GameSession session;

  Future<void> host(List<String> lines) async {
    _output.add(utf8.encode('${lines.join('\n')}\n'));
    await pumpEventQueue();
  }

  Future<void> closeOutput() async {
    await _output.close();
    await pumpEventQueue();
  }
}

void main() {
  group('commands', () {
    test('encode as one line each', () {
      expect(jsonDecode(StepCommand(12).encode()), {
        'cmd': 'step',
        'ticks': 12,
      });
      expect(jsonDecode(const ActionCommand('crew.a', 'accelerate').encode()), {
        'cmd': 'action',
        'crewId': 'crew.a',
        'value': 'accelerate',
      });
      expect(
        jsonDecode(const SignalCommand('crew.a', OwnerSignal.careful).encode()),
        {'cmd': 'signal', 'crewId': 'crew.a', 'value': 'careful'},
      );
      expect(jsonDecode(const QuitCommand().encode()), {'cmd': 'quit'});
      final start = const StartCommand({'kind': 'race-setup', 'raceId': 'x'})
          .encode();
      expect(start.contains('\n'), isFalse);
      expect(jsonDecode(start), {
        'cmd': 'start',
        'setup': {'kind': 'race-setup', 'raceId': 'x'},
      });
    });

    test('a step runs at least one tick', () {
      expect(() => StepCommand(0), throwsArgumentError);
    });
  });

  group('messages', () {
    test('hello carries the roster summary', () {
      final hello = parseSessionMessage(
        jsonDecode(_hello()) as Map<String, Object?>,
      ) as SessionHello;
      expect(hello.stepTicks, 10);
      expect(hello.roster.rosterId, 'roster.test');
      expect(hello.roster.nameOf('driver.a'), 'Анна');
      expect(hello.roster.nameOf('horse.a'), 'Ветер');
      expect(hello.roster.nameOf('nobody'), 'nobody');
      expect(hello.roster.tracks.single.laneCount, 4);
      expect(
        hello.roster.tracks.single.sections.single['sectionId'],
        'straight.home',
        reason: 'the window copies a track\'s sections to edit it (H1)',
      );
      expect(hello.roster.raceTypes.map((r) => r.category), [1, 2]);
      expect(hello.roster.raceTypes.last.maxCrews, 6);
      expect(hello.roster.raceTypes.first.laps, isNull);
    });

    test('chariot parts: names, kinds and parameters (H2)', () {
      final roster = (parseSessionMessage(
        jsonDecode(_hello()) as Map<String, Object?>,
      ) as SessionHello).roster;
      expect(roster.componentsOf('frame').single.parameters, {
        'massKg': 130.0,
        'handling': 1.05,
      });
      expect(roster.nameOf('frame.light'), 'Лёгкий каркас');
      expect(
        roster.nameOf('gear.plain'),
        'gear.plain',
        reason: 'no name: the ID',
      );
      expect(roster.componentsOf('harness'), isEmpty);
      for (final bad in <Object?>[
        3,
        {'typeId': 'x', 'kind': 'wheel'},
        {'typeId': 'x', 'kind': 'frame', 'parameters': 2},
        {
          'typeId': 'x',
          'kind': 'frame',
          'parameters': {'massKg': 'heavy'},
        },
        {'kind': 'frame'},
      ]) {
        final hello = jsonDecode(_hello()) as Map<String, Object?>;
        ((hello['roster']! as Map<String, Object?>)['componentTypes']!
                as List<Object?>)
            .add(bad);
        expect(
          () => parseSessionMessage(hello),
          throwsA(isA<SessionProtocolException>()),
          reason: '$bad',
        );
      }
    });

    test('characters\' values and the skill and trait lists (H3)', () {
      final hello = jsonDecode(_hello()) as Map<String, Object?>;
      final roster = hello['roster']! as Map<String, Object?>;
      final driver =
          (roster['drivers']! as List<Object?>).first! as Map<String, Object?>;
      driver['attributes'] = {'will': 5, 'charisma': 6};
      driver['skills'] = {'reins': 4};
      driver['traits'] = ['trait.proud'];
      driver['worldview'] = {'others': 'kind', 'emotions': 'quiet'};
      roster['skills'] = [
        {
          'skillId': 'reins',
          'name': 'Вожжи',
          'roles': ['driver'],
        },
        {
          'skillId': 'obedience',
          'roles': ['horse'],
        },
      ];
      roster['traits'] = [
        {
          'traitId': 'trait.proud',
          'name': 'Гордый',
          'roles': ['driver', 'horse'],
        },
      ];
      final summary = (parseSessionMessage(hello) as SessionHello).roster;
      final id = driver['characterId']! as String;
      final values = summary.values[id]!;
      expect(values.role, 'driver');
      expect(values.attributes['will'], 5);
      expect(values.attributes['charisma'], 6);
      expect(values.attributes['beauty'], 3, reason: 'a missing value is 3');
      expect(values.skills, {'reins': 4});
      expect(values.traits, ['trait.proud']);
      expect(values.worldview.others, 'kind');
      expect(values.worldview.rules, 'conformist', reason: 'the default');
      expect(values.worldview.emotions, 'quiet');
      expect(summary.values.length, 1, reason: 'names only: no values');
      expect(summary.skillList.map((s) => s.id), ['reins', 'obedience']);
      expect(summary.catalogName('reins'), 'Вожжи');
      expect(summary.catalogName('obedience'), 'obedience');
      expect(summary.catalogName('trait.proud'), 'Гордый');
      expect(summary.traitList.single.roles, ['driver', 'horse']);
      // Back to JSON as the setup sends it.
      expect(values.toJson(id)['worldview'], {
        'others': 'kind',
        'rules': 'conformist',
        'emotions': 'quiet',
      });
      for (final (key, bad) in <(String, Object?)>[
        ('attributes', {'will': 7}),
        ('attributes', {'will': 0}),
        ('attributes', {'will': 'high'}),
        ('skills', {'reins': 2.5}),
        ('worldview', {'others': 'nice'}),
        ('worldview', 'kind'),
        ('traits', 'trait.proud'),
        ('attributes', {'luck': 3}),
        ('worldview', {'mood': 'kind'}),
      ]) {
        final h = jsonDecode(_hello()) as Map<String, Object?>;
        (((h['roster']! as Map<String, Object?>)['drivers']! as List<Object?>)
                    .first!
                as Map<String, Object?>)[key] =
            bad;
        expect(
          () => parseSessionMessage(h),
          throwsA(isA<SessionProtocolException>()),
          reason: '$key: $bad',
        );
      }
      final h = jsonDecode(_hello()) as Map<String, Object?>;
      for (final roles in <Object?>[
        'driver',
        <String>[],
        ['rider'],
      ]) {
        (h['roster']! as Map<String, Object?>)['skills'] = [
          {'skillId': 'x', 'roles': roles},
        ];
        expect(
          () => parseSessionMessage(h),
          throwsA(isA<SessionProtocolException>()),
          reason: '$roles',
        );
      }
    });

    test('relationships, horses\' too; a missing pair is 0 (H4)', () {
      final hello = jsonDecode(_hello()) as Map<String, Object?>;
      final roster = hello['roster']! as Map<String, Object?>;
      roster['relationships'] = [
        {
          'fromId': 'driver.a',
          'toId': 'horse.a',
          'affection': 2,
          'trust': -3,
          'respect': 1,
        },
        {'fromId': 'horse.a', 'toId': 'driver.a', 'trust': 1},
      ];
      final summary = (parseSessionMessage(hello) as SessionHello).roster;
      expect(
        summary.relationOf('driver.a', 'horse.a'),
        const Relation(affection: 2, trust: -3, respect: 1),
      );
      expect(summary.relationOf('horse.a', 'driver.a').trust, 1);
      expect(summary.relationOf('horse.a', 'driver.a').affection, 0);
      expect(summary.relationOf('driver.a', 'nobody'), Relation.none);
      expect(summary.relationOf('driver.a', 'nobody').isNone, isTrue);
      expect(
        const Relation(trust: 2).withValue('respect', -1).toJson('a', 'b'),
        {'fromId': 'a', 'toId': 'b', 'affection': 0, 'trust': 2, 'respect': -1},
      );
      for (final bad in <Object?>[
        3,
        {'fromId': 'a', 'toId': 'b', 'trust': 4},
        {'fromId': 'a', 'toId': 'b', 'trust': 1.5},
        {'fromId': 'a', 'toId': 'b', 'love': 1},
        {'toId': 'b'},
      ]) {
        final h = jsonDecode(_hello()) as Map<String, Object?>;
        (h['roster']! as Map<String, Object?>)['relationships'] = [bad];
        expect(
          () => parseSessionMessage(h),
          throwsA(isA<SessionProtocolException>()),
          reason: '$bad',
        );
      }
    });

    test('a track section that is not an object is refused', () {
      final hello = jsonDecode(_hello()) as Map<String, Object?>;
      final roster = hello['roster']! as Map<String, Object?>;
      final track =
          (roster['tracks']! as List<Object?>).single! as Map<String, Object?>;
      track['sections'] = [3];
      expect(
        () => parseSessionMessage(hello),
        throwsA(isA<SessionProtocolException>()),
      );
    });

    test('decision options', () {
      final decision = parseSessionMessage(
        jsonDecode(_decision) as Map<String, Object?>,
      ) as SessionDecision;
      expect(decision.crewId, 'crew.a');
      expect(decision.options.first.available, isTrue);
      expect(decision.options.first.utility, 4.5);
      expect(decision.options.last.failed, 'rival_ahead_close');
    });

    test('refuses what race-session/1 does not say', () {
      for (final bad in [
        {'kind': 'session.hello', 'protocol': 'other', 'schemaVersion': 1},
        {
          'kind': 'session.hello',
          'protocol': 'race-session',
          'schemaVersion': 2,
          'stepTicks': 1,
          'rosterView': 'public',
          'roster': _roster,
        },
        {
          'kind': 'session.hello',
          'protocol': 'race-session',
          'schemaVersion': 1,
          'stepTicks': 1,
          'rosterView': 'secret',
          'roster': _roster,
        },
        {
          'kind': 'session.decision',
          'tick': 1,
          'crewId': 'c',
          'options': [
            {'actionId': 'a', 'available': false, 'failed': 5},
          ],
        },
        {
          'kind': 'session.decision',
          'tick': 1,
          'crewId': 'c',
          'options': [
            {'actionId': 'a', 'available': true, 'utility': 'high'},
          ],
        },
        {'kind': 'session.paused', 'tick': 1, 'reason': 'nap'},
        {'kind': 'session.paused', 'tick': 1.5, 'reason': 'step'},
        {'kind': 'session.started', 'raceId': 'r'},
        {'kind': 'session.unknown'},
      ]) {
        expect(
          () => parseSessionMessage(bad),
          throwsA(isA<SessionProtocolException>()),
          reason: '$bad',
        );
      }
    });
  });

  group('session', () {
    test('connects, starts, steps, decides', () async {
      final h = _Harness();
      expect(h.session.status, GameStatus.connecting);
      await h.host([_hello(stepTicks: 5)]);
      expect(h.session.status, GameStatus.idle);
      expect(h.session.roster!.drivers.single.name, 'Анна');

      h.session.start({'kind': 'race-setup'});
      expect(h.session.status, GameStatus.busy);
      expect(jsonDecode(h.sent.single), containsPair('cmd', 'start'));
      await h.host([
        _started,
        _begin,
        _snapshot(0),
        '{"kind":"session.paused","tick":0,"reason":"step"}',
      ]);
      expect(h.session.status, GameStatus.ready);
      expect(h.session.started!.playerCrews, ['crew.a']);
      expect(h.session.race!.begin!.raceId, 'demo.oval.surfaces');
      expect(h.session.race!.snapshots, hasLength(1));
      expect(h.session.race!.live, isTrue);

      h.session.step();
      expect(jsonDecode(h.sent.last), {'cmd': 'step', 'ticks': 5});
      await h.host([
        _snapshot(1),
        _snapshot(2),
        _decision,
        '{"kind":"session.paused","tick":3,"reason":"decision"}',
      ]);
      expect(h.session.status, GameStatus.deciding);
      expect(h.session.tick, 3);
      expect(h.session.pendingDecisions.single.crewId, 'crew.a');
      expect(h.session.race!.snapshots, hasLength(3));

      h.session.act('crew.a', 'accelerate');
      await h.host(['{"kind":"session.accepted","cmd":"action"}']);
      expect(h.session.pendingDecisions, isEmpty);
      expect(h.session.status, GameStatus.ready);

      h.session.signal('crew.a', OwnerSignal.push);
      await h.host([
        '{"kind":"session.rejected","cmd":"signal","reason":"crew_not_racing","issues":["the crew is not racing"]}',
      ]);
      expect(h.session.lastRejection!.reason, 'crew_not_racing');
      expect(h.session.status, GameStatus.ready);
      expect(h.session.faulted, isFalse);

      h.session.step(2);
      await h.host([
        _snapshot(3),
        '{"kind":"end","reason":"completed"}',
        '{"kind":"session.outcome","outcome":{"kind":"race-outcome","result":"finished"}}',
        '{"kind":"session.paused","tick":4,"reason":"completed"}',
      ]);
      expect(h.session.status, GameStatus.finished);
      expect(h.session.outcome!.result, 'finished');
      expect(h.session.race!.end!.reason, EndReason.completed);
      expect(h.session.race!.live, isFalse);
      expect(
        h.session.lastRejection,
        isNull,
        reason: 'cleared by the next reply',
      );

      h.session.quit();
      await h.host(['{"kind":"session.accepted","cmd":"quit"}']);
      expect(h.session.status, GameStatus.closed, reason: 'quit accepted');
      expect(() => h.session.step(), throwsStateError);
      await h.closeOutput();
      expect(h.session.status, GameStatus.closed);
      expect(() => h.session.step(), throwsStateError);
    });

    test('a refused start leaves the session idle', () async {
      final h = _Harness();
      await h.host([_hello()]);
      h.session.start({'kind': 'race-setup'});
      await h.host([
        '{"kind":"session.rejected","cmd":"start","reason":"invalid_setup","issues":["unknown_track at trackId: no track"]}',
      ]);
      expect(h.session.status, GameStatus.idle);
      expect(h.session.lastRejection!.issues.single, contains('unknown_track'));
    });

    test('a new start replaces the race', () async {
      final h = _Harness();
      await h.host([_hello()]);
      h.session.start({});
      await h.host([
        _started,
        _begin,
        _snapshot(0),
        '{"kind":"session.paused","tick":0,"reason":"step"}',
      ]);
      final first = h.session.race!;
      h.session.start({});
      await h.host([
        '{"kind":"end","reason":"aborted"}',
        _started,
        _begin,
        _snapshot(0),
        '{"kind":"session.paused","tick":0,"reason":"step"}',
      ]);
      expect(first.end!.reason, EndReason.aborted);
      expect(identical(h.session.race, first), isFalse);
      expect(h.session.race!.snapshots, hasLength(1));
      expect(h.session.status, GameStatus.ready);
    });

    test('messages are also a stream', () async {
      final h = _Harness();
      final seen = <SessionMessage>[];
      h.session.messages.listen(seen.add);
      await h.host([_hello()]);
      expect(seen.single, isA<SessionHello>());
    });

    test('protocol errors stop the session', () async {
      for (final lines in [
        [_started],
        [_hello(), _hello()],
        [_hello(), _begin],
        [_hello(), '{"kind":"session.accepted","cmd":"step"}'],
        [_hello(), _started],
        [_hello(), 'not json'],
        [_hello(), '[1]'],
        [_hello(), '{"no":"kind"}'],
      ]) {
        final h = _Harness();
        await h.host(lines);
        expect(h.session.status, GameStatus.failed, reason: '$lines');
        expect(h.session.error, isNotNull);
      }
    });

    test('a malformed field never leaves the window waiting', () async {
      final h = _Harness();
      await h.host([_hello()]);
      h.session.start({});
      await h.host([
        _started,
        _begin,
        _snapshot(0),
        '{"kind":"session.paused","tick":0,"reason":"step"}',
      ]);
      h.session.step(1);
      await h.host([
        '{"kind":"session.decision","tick":0,"crewId":"crew.a","options":[{"actionId":"a","available":false,"failed":5}]}',
        '{"kind":"session.paused","tick":0,"reason":"decision"}',
      ]);
      expect(h.session.status, GameStatus.failed);
      expect(h.session.error, contains('failed'));
    });

    test('a faulted race is finished without an outcome', () async {
      final h = _Harness();
      await h.host([_hello()]);
      h.session.start({});
      await h.host([
        _started,
        _begin,
        _snapshot(0),
        '{"kind":"session.paused","tick":0,"reason":"step"}',
      ]);
      h.session.step(10);
      await h.host([
        _snapshot(1),
        '{"kind":"end","reason":"faulted"}',
        '{"kind":"session.paused","tick":5,"reason":"faulted"}',
      ]);
      expect(h.session.status, GameStatus.finished);
      expect(h.session.faulted, isTrue);
      expect(h.session.outcome, isNull);
    });

    test('a send that fails stops the session', () async {
      final output = StreamController<List<int>>();
      final session = GameSession(
        output: output.stream,
        send: (_) => throw const FileSystemException('stdin closed'),
      );
      output.add(utf8.encode('${_hello()}\n'));
      await pumpEventQueue();
      session.step(1);
      expect(session.status, GameStatus.failed);
      expect(session.error, contains('cannot send step'));
      await output.close();
    });

    test('a reply naming another command is an error', () async {
      final h = _Harness();
      await h.host([_hello()]);
      h.session.step(1);
      await h.host(['{"kind":"session.accepted","cmd":"action"}']);
      expect(h.session.status, GameStatus.failed);
    });

    test('a race frame out of order is an error', () async {
      final h = _Harness();
      await h.host([_hello()]);
      h.session.start({});
      await h.host([_started, _snapshot(0)]);
      expect(h.session.status, GameStatus.failed);
    });

    test('output that ends inside a line is an error', () async {
      final h = _Harness();
      await h.host([_hello()]);
      h._output.add(utf8.encode('{"kind":"session.pa'));
      await h.closeOutput();
      expect(h.session.status, GameStatus.failed);
    });
  });

  // The real host, when it is built (cmake --build build). RACE_CLI may name it.
  final cli =
      Platform.environment['RACE_CLI'] ??
      '${Directory.current.path}/../../../build/race-cli';
  final roster =
      '${Directory.current.path}/../../../fixtures/roster/default_roster.json5';
  final rules =
      '${Directory.current.path}/../../../fixtures/rules/baseline.json';
  final relations =
      '${Directory.current.path}/../../../fixtures/roster/default_relations.json5';
  final setupFile =
      '${Directory.current.path}/../../../fixtures/roster/default_setup.json5';
  test(
    'plays the default race against race-cli serve',
    () async {
      final process = await Process.start(cli, [
        'serve',
        roster,
        '--relations',
        relations,
        '--rules',
        rules,
      ]);
      final session = GameSession(
        output: process.stdout,
        send: (line) => process.stdin.writeln(line),
      );
      unawaited(process.stderr.drain<void>());
      Future<void> settle() async {
        while (session.status == GameStatus.busy ||
            session.status == GameStatus.connecting) {
          await Future<void>.delayed(const Duration(milliseconds: 2));
        }
      }

      await settle();
      expect(session.roster!.rosterId, 'roster.default');
      final setupText = File(setupFile)
          .readAsLinesSync()
          .where((l) => !l.startsWith('//'))
          .join('\n');
      session.start(jsonDecode(setupText) as Map<String, Object?>);
      await settle();
      expect(session.status, GameStatus.ready);
      var decisions = 0;
      for (var i = 0; i < 2000 && session.status != GameStatus.finished; i++) {
        if (session.status == GameStatus.deciding) {
          final decision = session.pendingDecisions.first;
          final open = decision.options.where((o) => o.available).toList()
            ..sort((a, b) => (b.utility ?? 0).compareTo(a.utility ?? 0));
          session.act(decision.crewId, open.first.actionId);
          decisions++;
        } else {
          session.step(25);
        }
        await settle();
        expect(session.status, isNot(GameStatus.failed), reason: session.error);
      }
      expect(session.status, GameStatus.finished);
      expect(decisions, greaterThan(0));
      expect(session.outcome!.result, 'finished');
      final race = session.race!;
      expect(race.error, isNull);
      expect(race.end!.reason, EndReason.completed);
      expect(race.snapshots.last.tick, session.tick);
      session.quit();
      await settle();
      expect(await process.exitCode, 0);
      await process.stdin.close();
    },
    skip: File(cli).existsSync() ? false : 'race-cli is not built at $cli',
    timeout: const Timeout(Duration(minutes: 2)),
  );
}
