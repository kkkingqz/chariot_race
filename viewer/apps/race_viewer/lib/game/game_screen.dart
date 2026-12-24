import 'dart:async';
import 'dart:math' as math;

import 'package:flutter/gestures.dart';
import 'package:flutter/scheduler.dart';
import 'package:flutter/services.dart';
import 'package:material_ui/material_ui.dart';
import 'package:race_presentation_protocol/race_session.dart';
import 'package:race_vector_prepare/race_vector_prepare.dart';

import '../painter/prepared_frame_painter.dart';
import '../painter/view_camera.dart';
import '../player/player_controller.dart';
import 'crew_card.dart';
import 'crew_panels.dart';
import 'game_texts.dart';
import 'prestart_panel.dart';
import 'quick_setup.dart';
import 'race_choice.dart';
import 'section_legend.dart';

/// Chooses the setup of the next race from the roster; null: none possible.
typedef ChooseSetup = Map<String, Object?>? Function(
  RosterSummary roster,
  int race,
);

/// The game window (stage G4, owner 2026-12-22): four parts — top left the
/// participants, in the middle the map (the only part that zooms), top right
/// the player's chariot; at the bottom across the window the log and the
/// controls (step, the player's action choice, signals).
///
/// It drives a [GameSession] (race-session/1, ADR-0020): it starts a race,
/// sends steps and answers, and plays each step's snapshots smoothly up to
/// the newest one.
class GameScreen extends StatefulWidget {
  const GameScreen({
    super.key,
    required this.session,
    required this.glyphs,
    required this.darkMode,
    this.chooseSetup,
    this.hostExit,
    this.initialSpeed = 1,
    this.initialSeed,
  });

  /// The seed the pre-start window offers first; null: one from the clock.
  final int? initialSeed;

  /// Playback speed at the start (× race time).
  final double initialSpeed;

  final GameSession session;
  final GlyphCatalog glyphs;
  final ValueNotifier<bool> darkMode;

  /// Picks each race's setup without asking (tests, `--game --quick`); null:
  /// the player chooses in the pre-start window (G5).
  final ChooseSetup? chooseSetup;
  final Future<int>? hostExit;

  @override
  State<GameScreen> createState() => GameScreenState();
}

/// A line of the log, at the tick it belongs to.
final class LogLine {
  const LogLine(
    this.tick,
    this.text, {
    this.important = false,
    this.intro = false,
  });
  final int tick;
  final String text;
  final bool important;

  /// The race's opening note: first in the log.
  final bool intro;
}

class GameScreenState extends State<GameScreen>
    with SingleTickerProviderStateMixin {
  GameSession get _session => widget.session;
  PlayerController? _player;
  SessionRaceRecording? _playerRace;
  late final Ticker _ticker;
  Duration _lastElapsed = Duration.zero;
  ViewCamera? _camera;
  Size _viewport = Size.zero;
  StreamSubscription<SessionMessage>? _messages;
  final _sessionLog = <LogLine>[];
  Map<String, String> _chariots = const {};

  /// H6: this race's chariot parts by crew, its choice (null for a quick
  /// race: the roster's values), and the crew whose card is open.
  Map<String, (String, String, String)> _parts = const {};
  RaceChoice? _raceChoice;
  String? _cardCrew;
  Map<String, (String, String, String)>? _pendingParts;
  RaceChoice? _pendingChoice;
  String _raceTitle = '';

  /// The pre-start window is up (G5).
  bool _choosing = false;
  RaceChoice? _lastChoice;

  /// The choice being edited; kept when the panel goes («Вернуться к заезду»).
  RaceChoice? _draft;

  /// Title and chariots of a start sent, applied once the host starts it: a
  /// refused start leaves the race on screen as it was.
  String? _pendingTitle;
  Map<String, String>? _pendingChariots;

  /// Why the host refused the last start.
  String? _startProblem;
  final _random = math.Random();

  /// Why a start cannot be sent now; null: it can.
  String? get _startBlocked => switch (_session.status) {
    GameStatus.busy => 'Симуляция занята, подождите…',
    GameStatus.connecting => 'Симуляция запускается…',
    GameStatus.failed =>
      'Связь с симуляцией прервалась: ${_session.error ?? ''}',
    GameStatus.closed =>
      'Симуляция закрыта${_hostExitCode == null ? '' : ' (код $_hostExitCode)'}: запустите игру снова.',
    _ => null,
  };
  int _races = 0;
  int? _stepTicks;
  bool _runToDecision = false;
  int? _hostExitCode;
  late double _speed = widget.initialSpeed;
  final _keys = FocusNode(debugLabel: 'game keys');

  static const stepChoices = [1, 5, 10, 25, 50, 100];

  bool get _dark => widget.darkMode.value;

  /// Steps of this size are sent by the step button.
  int get stepTicks => _stepTicks ?? _session.hello?.stepTicks ?? 10;

  @override
  void initState() {
    super.initState();
    _ticker = createTicker(_onTick);
    _session.addListener(_sessionChanged);
    _messages = _session.messages.listen(_message);
    unawaited(
      widget.hostExit?.then((code) {
        if (mounted) setState(() => _hostExitCode = code);
      }),
    );
    // The session may already be past hello (a test, a reconnect).
    _sessionChanged();
  }

  @override
  void dispose() {
    _ticker.dispose();
    _keys.dispose();
    _player?.dispose();
    _session.removeListener(_sessionChanged);
    unawaited(_messages?.cancel());
    super.dispose();
  }

  VectorContent get _content => VectorContent(
    theme: _dark ? RaceTheme.arenaDark : RaceTheme.arenaLight,
    glyphs: widget.glyphs,
  );

  void _sessionChanged() {
    if (!mounted) return;
    final status = _session.status;
    if (status == GameStatus.idle && _races == 0 && !_choosing) {
      if (widget.chooseSetup != null) {
        _startRace();
      } else if (_session.roster != null) {
        _choosing = true;
      }
    }
    _ensurePlayer();
    if (status != GameStatus.busy && status != GameStatus.ready) {
      _runToDecision = false;
    }
    _continueRun();
    if (status == GameStatus.failed || status == GameStatus.closed) {
      _noteEnd(status);
    }
    setState(_syncTicker);
  }

  /// «До решения» sends the next step only once the picture has caught up
  /// with the host, so nothing is shown or asked before the player sees it.
  void _continueRun() {
    if (_runToDecision && _session.status == GameStatus.ready && caughtUp) {
      _session.step(50);
    }
  }

  bool _endNoted = false;

  /// The host's end shows in the log once, with why.
  void _noteEnd(GameStatus status) {
    if (_endNoted) return;
    _endNoted = true;
    final error = _session.error;
    final exit = _hostExitCode;
    _sessionLog.add(
      LogLine(
        _player?.lastTick ?? 0,
        status == GameStatus.failed
            ? 'Связь с симуляцией прервалась: ${error ?? 'без причины'}'
            : 'Симуляция завершилась${exit == null ? '' : ' (код $exit)'}.',
      ),
    );
  }

  /// The picture shows the tick the host waits at: what the host said about
  /// it (a decision, the result) can be shown and answered.
  bool get caughtUp {
    final player = _player;
    final tick = _session.tick;
    if (player == null || tick == null) return false;
    return player.tick >= tick && player.lastTick >= tick;
  }

  void _startRace() {
    final roster = _session.roster;
    if (roster == null) return;
    _races++;
    final choose =
        widget.chooseSetup ??
        (r, n) => quickSetup(
          r,
          seed: DateTime.now().millisecondsSinceEpoch % 1000000,
        );
    final setup = choose(roster, _races);
    _startWith(roster, setup);
  }

  /// Starts the race of the pre-start window's choice.
  void _startChoice(RaceChoice choice) {
    final roster = _session.roster;
    if (roster == null || _startBlocked != null) return;
    _races++;
    _lastChoice = choice;
    _draft = null;
    _startProblem = null;
    setState(() => _choosing = false);
    _startWith(roster, choice.toSetup(), choice: choice.copy());
  }

  void _startWith(
    RosterSummary roster,
    Map<String, Object?>? setup, {
    RaceChoice? choice,
  }) {
    if (setup == null) {
      _sessionLog.add(
        const LogLine(
          0,
          'В составе не набрать ни одного экипажа.',
          important: true,
        ),
      );
      return;
    }
    final chariots = <String, String>{};
    final parts = <String, (String, String, String)>{};
    final crews = setup['crews'];
    if (crews is List<Object?>) {
      for (final crew in crews) {
        if (crew is! Map<String, Object?>) continue;
        final crewId = crew['crewId'];
        if (crewId is! String) continue;
        if (crew['chariotId'] case final String chariot) {
          chariots[crewId] = chariot;
        } else if ((
              crew['frameTypeId'],
              crew['runningGearTypeId'],
              crew['harnessTypeId'],
            )
            case (final String f, final String g, final String h)) {
          // A chariot of parts (H2) reads as its parts.
          chariots[crewId] = chariotNameOf(roster, f, g, h);
          parts[crewId] = (f, g, h);
        }
      }
    }
    _pendingChariots = chariots;
    _pendingParts = parts;
    _pendingChoice = choice;
    final ownTrack = setup['track'];
    _pendingTitle = [
      if (ownTrack is Map<String, Object?> && ownTrack['name'] is String)
        ownTrack['name']! as String,
      for (final t in roster.tracks)
        if (t.trackId == setup['trackId']) t.name,
      for (final r in roster.raceTypes)
        if (r.raceTypeId == setup['raceTypeId']) r.name,
    ].join(' · ');
    _session.start(setup);
  }

  /// A new race gets a new player; the old one goes with its race.
  void _ensurePlayer() {
    final race = _session.race;
    if (race == null || race.begin == null || race.snapshots.isEmpty) return;
    if (!identical(race, _playerRace)) {
      _player?.dispose();
      _player = PlayerController(race, _content, liveLagSeconds: 0)
        ..speed = _speed
        ..addListener(_playerChanged);
      _playerRace = race;
      _camera = null;
    }
    final player = _player!;
    player.recordingChanged();
    if (!player.atEdge && !player.playing) player.play();
  }

  void _playerChanged() {
    if (mounted) setState(_syncTicker);
  }

  void _syncTicker() {
    final playing = _player?.playing ?? false;
    if (playing && !_ticker.isActive) {
      _lastElapsed = Duration.zero;
      _ticker.start();
    } else if (!playing && _ticker.isActive) {
      _ticker.stop();
    }
  }

  void _onTick(Duration elapsed) {
    final delta = elapsed - _lastElapsed;
    _lastElapsed = elapsed;
    final player = _player;
    if (player == null) return;
    player.advance(delta);
    // Arrived at the newest snapshot of the step: stop until the next one.
    if (player.atEdge) {
      player.pause();
      _continueRun();
    }
  }

  int get _tickNow => _session.tick ?? 0;

  /// The tick on screen: lines about what the player just did go there.
  int get _shownTick => _player?.snapshot.tick ?? 0;

  void _message(SessionMessage message) {
    if (!mounted) return;
    switch (message) {
      case SessionStarted():
        // The start was accepted: its title and chariots are this race's.
        _raceTitle = _pendingTitle ?? '';
        _chariots = _pendingChariots ?? const {};
        _parts = _pendingParts ?? const {};
        _raceChoice = _pendingChoice;
        _cardCrew = null;
        _pendingTitle = null;
        _pendingChariots = null;
        _pendingParts = null;
        _pendingChoice = null;
        _endNoted = false;
        // A new race starts a new log.
        _sessionLog.clear();
        _sessionLog.add(
          LogLine(
            0,
            'Заезд ${_raceTitle.isEmpty ? message.raceId : _raceTitle}: жмите «Шаг», решения — внизу справа.',
            important: true,
            intro: true,
          ),
        );
      case SessionDecision():
        _sessionLog.add(
          LogLine(message.tick, 'Нужно решение вознице', important: true),
        );
      case SessionRejected():
        _sessionLog.add(
          LogLine(_shownTick, GameTexts.rejection(message), important: true),
        );
        // A refused start goes back to the choice, with why.
        if (message.cmd == 'start') {
          _pendingTitle = null;
          _pendingChariots = null;
          _pendingParts = null;
          _pendingChoice = null;
        }
        if (message.cmd == 'start' && widget.chooseSetup == null) {
          _startProblem = GameTexts.rejection(message);
          _choosing = true;
        }
      case SessionOutcome():
        // The outcome comes before the last pause: its tick is the race's end.
        final ticks = message.outcome['ticks'];
        _sessionLog.add(
          LogLine(
            ticks is int
                ? ticks
                : _session.race?.snapshots.lastOrNull?.tick ?? _tickNow,
            _outcomeText(message),
            important: true,
          ),
        );
      case SessionPaused() when message.reason == PauseReason.faulted:
        _sessionLog.add(
          LogLine(
            message.tick,
            GameTexts.pause(message.reason),
            important: true,
          ),
        );
      default:
        break;
    }
  }

  String _outcomeText(SessionOutcome outcome) {
    final names = _names;
    final result = outcome.result;
    final classification = outcome.outcome['classification'];
    final first = classification is List<Object?> && classification.isNotEmpty
        ? classification.first
        : null;
    // A winner only when somebody placed: unplaced crews come last by ID.
    final winner =
        first is Map<String, Object?> &&
            first['crewId'] is String &&
            first['place'] == 1 &&
            names != null
        ? names.crew(first['crewId']! as String)
        : null;
    final player = _session.started?.playerCrews.firstOrNull;
    int? playerPlace;
    if (classification is List<Object?>) {
      for (final entry in classification) {
        if (entry is Map<String, Object?> &&
            entry['crewId'] == player &&
            entry['place'] is int) {
          playerPlace = entry['place']! as int;
        }
      }
    }
    return [
      'Итог: ${GameTexts.result(result)}',
      if (winner != null) 'первым пришёл $winner',
      if (playerPlace != null) 'ваше место $playerPlace',
    ].join(', ');
  }

  RaceNames? get _names {
    final player = _player;
    if (player == null) return null;
    return RaceNames(
        player.begin,
        _session.roster,
        _session.started?.playerCrews ?? const [],
        chariots: _chariots,
        parts: _parts,
        values: (id) =>
            _raceChoice?.valuesOf(id) ?? _session.roster?.values[id],
        relation: (a, b) =>
            _raceChoice?.relationOf(a, b) ??
            _session.roster?.relationOf(a, b) ??
            Relation.none,
      )
      ..finishOrder = [
        for (final e in player.recording.effects)
          if (e.effectId == 'finish_crossed' &&
              e.tick <= player.tick &&
              e.subjects.isNotEmpty)
            e.subjects.first,
      ];
  }

  void _step() {
    _keys.requestFocus();
    if (_session.status != GameStatus.ready || _runToDecision) return;
    _session.step(stepTicks);
  }

  void _toDecision() {
    _keys.requestFocus();
    if (_runToDecision) {
      setState(() => _runToDecision = false);
      return;
    }
    if (_session.status != GameStatus.ready) return;
    setState(() => _runToDecision = true);
    _continueRun();
  }

  bool get _canAnswer => _session.status == GameStatus.deciding && caughtUp;

  void _act(SessionDecision decision, DecisionOption option) {
    _keys.requestFocus();
    if (!_canAnswer || !option.available) return;
    _sessionLog.add(
      LogLine(decision.tick, 'Вы: ${GameTexts.action(option.actionId)}'),
    );
    _session.act(decision.crewId, option.actionId);
  }

  Future<void> _signal(String crewId, OwnerSignal signal) async {
    if (signal == OwnerSignal.withdraw) {
      final sure = await showDialog<bool>(
        context: context,
        builder: (context) => AlertDialog(
          title: const Text('Снять колесницу с заезда?'),
          content: const Text('Вернуть её в заезд будет нельзя.'),
          actions: [
            TextButton(
              onPressed: () => Navigator.pop(context, false),
              child: const Text('Отмена'),
            ),
            FilledButton(
              onPressed: () => Navigator.pop(context, true),
              child: const Text('Снять'),
            ),
          ],
        ),
      );
      if (sure != true || !mounted) return;
    }
    // The host may have moved on (or gone) while the dialog was open.
    final status = _session.status;
    if (status != GameStatus.ready && status != GameStatus.deciding) return;
    _sessionLog.add(
      LogLine(_shownTick, 'Вы: сигнал «${GameTexts.signal(signal)}»'),
    );
    _session.signal(crewId, signal);
  }

  void _newRace() {
    if (_session.status != GameStatus.finished) return;
    if (widget.chooseSetup != null) {
      _startRace();
    } else {
      // The same choice with new dice: the same answers would replay the
      // same race otherwise.
      final next = (_draft ?? _lastChoice)?.copy()
        ?..seed = _random.nextInt(1000000);
      setState(() {
        _draft = next;
        _choosing = true;
      });
    }
  }

  /// Back to the pre-start window in the middle of a race: starting another
  /// race there ends this one, so ask first.
  Future<void> _chooseAgain() async {
    final open =
        _session.status == GameStatus.ready ||
        _session.status == GameStatus.deciding ||
        _session.status == GameStatus.busy;
    if (open) {
      final sure = await showDialog<bool>(
        context: context,
        builder: (context) => AlertDialog(
          title: const Text('Выбрать другой заезд?'),
          content: const Text(
            'Если начать новый заезд, этот закончится. Пока вы выбираете, к нему можно вернуться.',
          ),
          actions: [
            TextButton(
              onPressed: () => Navigator.pop(context, false),
              child: const Text('Отмена'),
            ),
            FilledButton(
              onPressed: () => Navigator.pop(context, true),
              child: const Text('К выбору'),
            ),
          ],
        ),
      );
      if (sure != true || !mounted) return;
    }
    setState(() {
      _runToDecision = false;
      _choosing = true;
    });
  }

  void _toggleTheme() {
    setState(() {
      widget.darkMode.value = !_dark;
      _player?.content = _content;
    });
  }

  set _playbackSpeed(double value) {
    setState(() {
      _speed = value;
      _player?.speed = value;
    });
  }

  @override
  Widget build(BuildContext context) {
    final player = _player;
    final names = _names;
    // Keys work when no control has the focus: a focused button or chip
    // keeps Space and Enter for itself.
    return Focus(
      focusNode: _keys,
      autofocus: true,
      onKeyEvent: (node, event) {
        // Esc closes the crew card wherever the focus is (H6).
        if (event is KeyDownEvent &&
            event.logicalKey == LogicalKeyboardKey.escape &&
            _cardCrew != null &&
            !_choosing) {
          setState(() => _cardCrew = null);
          return KeyEventResult.handled;
        }
        if (event is! KeyDownEvent || !node.hasPrimaryFocus || _choosing) {
          return KeyEventResult.ignored;
        }
        final key = event.logicalKey;
        final digit = key.keyId - LogicalKeyboardKey.digit1.keyId + 1;
        if (key == LogicalKeyboardKey.space) {
          _step();
        } else if (key == LogicalKeyboardKey.enter ||
            key == LogicalKeyboardKey.numpadEnter) {
          _enter();
        } else if (digit >= 1 && digit <= 9) {
          _choose(digit);
        } else if (key == LogicalKeyboardKey.keyF) {
          setState(() => _camera = null);
        } else {
          return KeyEventResult.ignored;
        }
        return KeyEventResult.handled;
      },
      child: Scaffold(
        appBar: AppBar(
          toolbarHeight: 44,
          title: Text(
            _choosing
                ? 'Гонка колесниц · выбор заезда'
                : player == null
                ? 'Гонка колесниц'
                : 'Гонка колесниц · ${_raceTitle.isEmpty ? player.begin.raceId : _raceTitle}',
            style: Theme.of(context).textTheme.titleMedium,
          ),
          actions: [
            if (_choosing && player != null)
              TextButton.icon(
                key: const Key('back-to-race'),
                onPressed: () => setState(() => _choosing = false),
                icon: const Icon(Icons.arrow_back),
                label: const Text('Вернуться к заезду'),
              ),
            if (!_choosing && player != null && widget.chooseSetup == null)
              TextButton.icon(
                key: const Key('choose-race'),
                onPressed: _chooseAgain,
                icon: const Icon(Icons.tune),
                label: const Text('Выбор заезда'),
              ),
            IconButton(
              tooltip: _dark ? 'Светлая тема' : 'Тёмная тема',
              icon: Icon(_dark ? Icons.light_mode : Icons.dark_mode),
              onPressed: _toggleTheme,
            ),
          ],
        ),
        body: _choosing && _session.roster != null
            ? PreStartPanel(
                key: ValueKey(_races),
                initial:
                    _draft ??
                    _lastChoice ??
                    RaceChoice.initial(
                      _session.roster!,
                      seed:
                          widget.initialSeed ??
                          DateTime.now().millisecondsSinceEpoch % 1000000,
                    ),
                problem: _startProblem,
                blocked: _startBlocked,
                content: _content,
                onChanged: (choice) => _draft = choice,
                onStart: _startChoice,
              )
            : player == null || names == null
            ? _waiting()
            : Column(
                children: [
                  Expanded(
                    child: Row(
                      crossAxisAlignment: CrossAxisAlignment.stretch,
                      children: [
                        SizedBox(
                          width: 270,
                          child: ParticipantsPanel(
                            snapshot: player.snapshot,
                            names: names,
                            open: _cardCrew,
                            onOpen: (id) => setState(
                              () => _cardCrew = _cardCrew == id ? null : id,
                            ),
                          ),
                        ),
                        const VerticalDivider(width: 1),
                        Expanded(child: _map(player, names)),
                        const VerticalDivider(width: 1),
                        SizedBox(
                          width: 290,
                          child: OwnCrewPanel(
                            snapshot: player.snapshot,
                            names: names,
                            crewId: _session.started?.playerCrews.firstOrNull,
                          ),
                        ),
                      ],
                    ),
                  ),
                  const Divider(height: 1),
                  SizedBox(
                    height: 290,
                    child: Row(
                      crossAxisAlignment: CrossAxisAlignment.stretch,
                      children: [
                        Expanded(child: _log(player, names)),
                        const VerticalDivider(width: 1),
                        SizedBox(
                          width: (MediaQuery.sizeOf(context).width * 0.5).clamp(
                            380.0,
                            640.0,
                          ),
                          child: _controls(player, names),
                        ),
                      ],
                    ),
                  ),
                ],
              ),
      ),
    );
  }

  Widget _waiting() {
    final error = _session.error;
    final rejection = _session.lastRejection;
    final exit = _hostExitCode;
    final text = error != null
        ? 'Связь с симуляцией прервалась: $error'
        : rejection != null
        ? GameTexts.rejection(rejection)
        : _session.status == GameStatus.closed
        ? 'Симуляция завершилась${exit == null ? '' : ' (код $exit)'}.'
        : _sessionLog.isNotEmpty
        ? _sessionLog.last.text
        : 'Запускаю симуляцию…';
    return Center(
      child: Padding(
        padding: const EdgeInsets.all(24),
        child: Text(text, key: const Key('game-waiting')),
      ),
    );
  }

  Widget _map(PlayerController player, RaceNames names) => LayoutBuilder(
    builder: (context, constraints) {
      final frame = player.frame;
      final size = constraints.biggest;
      if (_camera == null || size != _viewport) {
        _viewport = size;
        _camera ??= ViewCamera.fit(frame.bounds, size);
      }
      final camera = _camera!;
      return Stack(
        children: [
          Positioned.fill(
            child: Listener(
              onPointerSignal: (event) {
                if (event is PointerScrollEvent) {
                  setState(
                    () => _camera = camera.zoomFromWheel(
                      event.localPosition,
                      event.scrollDelta.dy,
                    ),
                  );
                }
              },
              child: GestureDetector(
                onPanUpdate: (details) =>
                    setState(() => _camera = _camera!.panBy(details.delta)),
                child: ClipRect(
                  child: CustomPaint(
                    key: const Key('game-map'),
                    size: size,
                    painter: PreparedFramePainter(frame, camera),
                  ),
                ),
              ),
            ),
          ),
          // H5: what the map's section colours mean; no labels on the map.
          Positioned(
            left: 6,
            bottom: 6,
            right: 60,
            child: MapLegend(
              kinds: player.begin.track.sections.map((s) => s.kind),
              theme: _content.theme,
            ),
          ),
          // H6: the card of the crew pressed in the participants list.
          if (_cardCrew case final crewId?)
            Positioned(
              top: 8,
              left: 8,
              bottom: 8,
              child: ConstrainedBox(
                constraints: BoxConstraints(
                  maxWidth: math.max(0, math.min(400, size.width - 60)),
                ),
                child: Align(
                  alignment: Alignment.topLeft,
                  child: CrewCard(
                    snapshot: player.snapshot,
                    names: names,
                    crewId: crewId,
                    onClose: () => setState(() => _cardCrew = null),
                  ),
                ),
              ),
            ),
          Positioned(
            top: 4,
            right: 4,
            child: IconButton.filledTonal(
              tooltip: 'Вписать трассу в окно (F)',
              icon: const Icon(Icons.fit_screen),
              onPressed: () => setState(() => _camera = null),
            ),
          ),
        ],
      );
    },
  );

  /// Bottom left: what happened, up to the tick on screen, newest at the bottom.
  Widget _log(PlayerController player, RaceNames names) {
    final shownTick = player.tick;
    final lines = <LogLine>[
      // At one tick: the race's start note, then what happened, then what
      // the host and the player said about it.
      if (_sessionLog.firstOrNull case final first? when first.intro) first,
      for (final effect in player.recording.effects)
        if (effect.tick <= shownTick)
          if (GameTexts.effect(effect, names.crew) case final text?)
            LogLine(effect.tick, text),
      for (final line in _sessionLog)
        if (line.tick <= shownTick && !line.intro) line,
    ];
    // Stable: lines of one tick keep the order above.
    final indexed = [for (var i = 0; i < lines.length; i++) (i, lines[i])]
      ..sort((a, b) {
        final byTick = a.$2.tick.compareTo(b.$2.tick);
        return byTick != 0 ? byTick : a.$1.compareTo(b.$1);
      });
    // The same line at one tick (three injured actors of a crew) shows once.
    lines.clear();
    var repeats = 1;
    for (var i = 0; i < indexed.length; i++) {
      final line = indexed[i].$2;
      final next = i + 1 < indexed.length ? indexed[i + 1].$2 : null;
      if (next != null && next.tick == line.tick && next.text == line.text) {
        repeats++;
        continue;
      }
      lines.add(
        repeats == 1
            ? line
            : LogLine(
                line.tick,
                '${line.text} (×$repeats)',
                important: line.important,
              ),
      );
      repeats = 1;
    }
    final theme = Theme.of(context);
    final seconds = player.begin.tickDurationUs / 1e6;
    return Column(
      crossAxisAlignment: CrossAxisAlignment.stretch,
      children: [
        Padding(
          padding: const EdgeInsets.fromLTRB(12, 8, 12, 4),
          child: Text('Журнал', style: theme.textTheme.titleSmall),
        ),
        Expanded(
          child: ListView.builder(
            key: const Key('game-log'),
            reverse: true,
            padding: const EdgeInsets.symmetric(horizontal: 12),
            itemCount: lines.length,
            itemBuilder: (context, i) {
              final line = lines[lines.length - 1 - i];
              return Padding(
                padding: const EdgeInsets.symmetric(vertical: 1),
                child: Text(
                  '${(line.tick * seconds).toStringAsFixed(1).padLeft(6)} с  ${line.text}',
                  style: theme.textTheme.bodySmall!.copyWith(
                    fontFeatures: const [FontFeature.tabularFigures()],
                    fontWeight: line.important ? FontWeight.w600 : null,
                  ),
                ),
              );
            },
          ),
        ),
      ],
    );
  }

  static final _compact = ButtonStyle(
    visualDensity: VisualDensity.compact,
    padding: WidgetStateProperty.all(
      const EdgeInsets.symmetric(horizontal: 12),
    ),
  );

  /// The options with keyboard numbers 1..9 for the open ones, in order.
  static List<(String?, DecisionOption)> _numbered(SessionDecision decision) {
    var n = 0;
    return [
      for (final option in decision.options)
        (option.available && n < 9 ? '${++n}' : null, option),
    ];
  }

  SessionDecision? get _decision {
    final player = _session.started?.playerCrews.firstOrNull;
    return _session.pendingDecisions
            .where((d) => d.crewId == player)
            .firstOrNull ??
        _session.pendingDecisions.firstOrNull;
  }

  /// Enter: the recommended action when a decision waits, else a step.
  void _enter() {
    final decision = _decision;
    if (decision == null || _session.status != GameStatus.deciding) {
      _step();
      return;
    }
    if (!_canAnswer) return;
    DecisionOption? best;
    for (final o in decision.options) {
      if (!o.available) continue;
      final rating = o.utility ?? double.negativeInfinity;
      if (best == null || rating > (best.utility ?? double.negativeInfinity)) {
        best = o;
      }
    }
    if (best != null) _act(decision, best);
  }

  /// Digits 1..9: the open option with that number.
  void _choose(int number) {
    final decision = _decision;
    if (decision == null || !_canAnswer) return;
    for (final (n, option) in _numbered(decision)) {
      if (n == '$number') _act(decision, option);
    }
  }

  /// Bottom right: step, the decision, signals, the race's state.
  Widget _controls(PlayerController player, RaceNames names) {
    final theme = Theme.of(context);
    final status = _session.status;
    final ready = status == GameStatus.ready;
    final playerCrew = _session.started?.playerCrews.firstOrNull;
    // A decision shows once the picture has reached it.
    final decision = caughtUp ? _decision : null;
    final canAnswer = _canAnswer;
    final stateText = switch (status) {
      GameStatus.ready => _runToDecision ? 'едет до решения…' : 'ждёт шага',
      GameStatus.deciding => caughtUp ? 'ждёт решения' : 'показ догоняет…',
      GameStatus.busy => 'считает…',
      GameStatus.finished =>
        _session.faulted ? 'остановлен сбоем' : 'заезд завершён',
      GameStatus.failed => 'связь прервалась',
      GameStatus.closed => 'симуляция закрыта',
      GameStatus.idle || GameStatus.connecting => 'запуск…',
    };
    double? best;
    for (final o in decision?.options ?? const <DecisionOption>[]) {
      final u = o.utility;
      if (o.available && u != null && (best == null || u > best)) best = u;
    }
    final tickSeconds = player.begin.tickDurationUs / 1e6;
    final open = status == GameStatus.ready || status == GameStatus.deciding;
    return Padding(
      padding: const EdgeInsets.fromLTRB(12, 8, 12, 8),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          Text(
            key: const Key('game-status'),
            'Тик ${player.snapshot.tick} · ${player.seconds.toStringAsFixed(1)} с · $stateText',
            style: theme.textTheme.titleSmall,
          ),
          const SizedBox(height: 6),
          Wrap(
            spacing: 4,
            runSpacing: 4,
            crossAxisAlignment: WrapCrossAlignment.center,
            children: [
              FilledButton.icon(
                key: const Key('game-step'),
                onPressed: ready && !_runToDecision ? _step : null,
                icon: const Icon(Icons.skip_next),
                label: Text('Шаг ($stepTicks)'),
              ),
              PopupMenuButton<int>(
                key: const Key('game-step-size'),
                tooltip: 'Размер шага',
                initialValue: stepTicks,
                onSelected: (value) => setState(() => _stepTicks = value),
                itemBuilder: (context) => [
                  for (final n in stepChoices)
                    PopupMenuItem(
                      value: n,
                      child: Text(
                        '$n тиков (${(n * tickSeconds).toStringAsFixed(1)} с)',
                      ),
                    ),
                ],
                child: const Padding(
                  padding: EdgeInsets.all(8),
                  child: Icon(Icons.tune),
                ),
              ),
              OutlinedButton(
                key: const Key('game-to-decision'),
                onPressed: _runToDecision || ready ? _toDecision : null,
                child: Text(_runToDecision ? 'Стоп' : 'До решения'),
              ),
              PopupMenuButton<double>(
                tooltip: 'Скорость показа',
                initialValue: _speed,
                onSelected: (value) => _playbackSpeed = value,
                itemBuilder: (context) => [
                  for (final s in const [0.5, 1.0, 2.0, 4.0, 8.0])
                    PopupMenuItem(value: s, child: Text('×$s')),
                ],
                child: Padding(
                  padding: const EdgeInsets.all(8),
                  child: Text('×$_speed'),
                ),
              ),
              if (status == GameStatus.finished)
                FilledButton.tonalIcon(
                  key: const Key('game-new-race'),
                  onPressed: _newRace,
                  icon: const Icon(Icons.replay),
                  label: const Text('Новый заезд'),
                ),
            ],
          ),
          const SizedBox(height: 6),
          Expanded(
            child: SingleChildScrollView(
              child: Column(
                crossAxisAlignment: CrossAxisAlignment.start,
                children: [
                  // The decision first: it is what the step stopped for.
                  if (decision != null) ...[
                    Text(
                      'Решение: что делать вознице ${names.crew(decision.crewId)}?',
                      style: theme.textTheme.bodyMedium!.copyWith(
                        fontWeight: FontWeight.w600,
                      ),
                    ),
                    const SizedBox(height: 4),
                    Wrap(
                      key: const Key('game-decision'),
                      spacing: 6,
                      runSpacing: 6,
                      children: [
                        for (final (number, option) in _numbered(decision))
                          _option(
                            decision,
                            option,
                            number,
                            recommended:
                                best != null &&
                                option.available &&
                                option.utility == best,
                            enabled: canAnswer && option.available,
                          ),
                      ],
                    ),
                    const SizedBox(height: 8),
                  ],
                  if (playerCrew != null && status != GameStatus.finished) ...[
                    Text('Сигнал владельца', style: theme.textTheme.bodySmall),
                    const SizedBox(height: 2),
                    Wrap(
                      key: const Key('game-signals'),
                      spacing: 4,
                      runSpacing: 4,
                      children: [
                        for (final signal in OwnerSignal.values)
                          ActionChip(
                            key: Key('signal-${signal.name}'),
                            visualDensity: VisualDensity.compact,
                            label: Text(GameTexts.signal(signal)),
                            onPressed: open
                                ? () => _signal(playerCrew, signal)
                                : null,
                          ),
                      ],
                    ),
                  ],
                ],
              ),
            ),
          ),
        ],
      ),
    );
  }

  Widget _option(
    SessionDecision decision,
    DecisionOption option,
    String? number, {
    required bool recommended,
    required bool enabled,
  }) {
    final label = [
      ?number,
      GameTexts.action(option.actionId),
      if (recommended) '· совет',
    ].join(' ');
    final onPressed = enabled ? () => _act(decision, option) : null;
    return Tooltip(
      message: option.available
          ? (recommended ? 'Совет: так оценивает расчёт' : '')
          : 'Недоступно: ${GameTexts.requirement(option.failed ?? '')}',
      child: recommended
          ? FilledButton(
              key: Key('action-${option.actionId}'),
              style: _compact,
              onPressed: onPressed,
              child: Text(label),
            )
          : OutlinedButton(
              key: Key('action-${option.actionId}'),
              style: _compact,
              onPressed: onPressed,
              child: Text(label),
            ),
    );
  }
}
