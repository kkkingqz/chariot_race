import 'dart:async';

import 'package:flutter/gestures.dart';
import 'package:flutter/scheduler.dart';
import 'package:flutter/services.dart';
import 'package:material_ui/material_ui.dart';
import 'package:race_presentation_protocol/race_session.dart';
import 'package:race_vector_prepare/race_vector_prepare.dart';

import '../painter/prepared_frame_painter.dart';
import '../painter/view_camera.dart';
import '../player/player_controller.dart';
import 'crew_panels.dart';
import 'game_texts.dart';
import 'quick_setup.dart';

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
  });

  final GameSession session;
  final GlyphCatalog glyphs;
  final ValueNotifier<bool> darkMode;

  /// Picks each race's setup; [quickSetup] until the pre-start window (G5).
  final ChooseSetup? chooseSetup;
  final Future<int>? hostExit;

  @override
  State<GameScreen> createState() => GameScreenState();
}

/// A line of the log, at the tick it belongs to.
final class LogLine {
  const LogLine(this.tick, this.text, {this.important = false});
  final int tick;
  final String text;
  final bool important;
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
  String _raceTitle = '';
  int _races = 0;
  int? _stepTicks;
  bool _runToDecision = false;
  int? _hostExitCode;
  double _speed = 1;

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
    if (status == GameStatus.idle && _races == 0) _startRace();
    _ensurePlayer();
    if (_runToDecision && status == GameStatus.ready) {
      _session.step(50);
    } else if (status != GameStatus.busy && status != GameStatus.ready) {
      _runToDecision = false;
    }
    setState(_syncTicker);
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
    final crews = setup['crews'];
    final chariots = <String, String>{};
    if (crews is List<Object?>) {
      for (final crew in crews) {
        if (crew is! Map<String, Object?>) continue;
        final driver = crew['driverId'];
        final chariot = crew['chariotId'];
        if (driver is! String || chariot is! String) continue;
        final crewId =
            crew['crewId'] as String? ??
            'crew.${driver.startsWith('driver.') ? driver.substring(7) : driver}';
        chariots[crewId] = chariot;
      }
    }
    _chariots = chariots;
    String nameOf<T>(
      List<T> list,
      String? id,
      String Function(T) idOf,
      String Function(T) nameOf,
    ) {
      for (final item in list) {
        if (idOf(item) == id) return nameOf(item);
      }
      return id ?? '';
    }

    _raceTitle = [
      nameOf(
        roster.tracks,
        setup['trackId'] as String?,
        (t) => t.trackId,
        (t) => t.name,
      ),
      nameOf(
        roster.raceTypes,
        setup['raceTypeId'] as String?,
        (r) => r.raceTypeId,
        (r) => r.name,
      ),
    ].where((s) => s.isNotEmpty).join(' · ');
    _raceTitle = [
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
    if (player.atEdge) player.pause();
  }

  int get _tickNow => _session.tick ?? 0;

  void _message(SessionMessage message) {
    if (!mounted) return;
    switch (message) {
      case SessionStarted():
        _sessionLog.add(
          LogLine(
            0,
            'Заезд ${_raceTitle.isEmpty ? message.raceId : _raceTitle}: жмите «Шаг», решения — внизу справа.',
            important: true,
          ),
        );
      case SessionDecision():
        _sessionLog.add(
          LogLine(message.tick, 'Нужно решение вознице', important: true),
        );
      case SessionRejected():
        _sessionLog.add(
          LogLine(_tickNow, GameTexts.rejection(message), important: true),
        );
      case SessionOutcome():
        _sessionLog.add(
          LogLine(_tickNow, _outcomeText(message), important: true),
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
    final winner =
        first is Map<String, Object?> &&
            first['crewId'] is String &&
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
      result == 'finished' ? 'Итог: заезд завершён' : 'Итог: $result',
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
    if (_session.status != GameStatus.ready) return;
    _session.step(stepTicks);
  }

  void _toDecision() {
    if (_session.status != GameStatus.ready) return;
    setState(() => _runToDecision = true);
    _session.step(50);
  }

  void _act(SessionDecision decision, DecisionOption option) {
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
    _sessionLog.add(
      LogLine(_tickNow, 'Вы: сигнал «${GameTexts.signal(signal)}»'),
    );
    _session.signal(crewId, signal);
  }

  void _newRace() {
    if (_session.status != GameStatus.finished) return;
    _startRace();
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
    return CallbackShortcuts(
      bindings: {
        const SingleActivator(LogicalKeyboardKey.space): _step,
        const SingleActivator(LogicalKeyboardKey.enter): _enter,
        for (var n = 1; n <= 9; n++)
          SingleActivator(
            LogicalKeyboardKey(LogicalKeyboardKey.digit1.keyId + n - 1),
          ): () =>
              _choose(n),
        const SingleActivator(LogicalKeyboardKey.keyF): () =>
            setState(() => _camera = null),
      },
      child: Focus(
        autofocus: true,
        child: Scaffold(
          appBar: AppBar(
            toolbarHeight: 44,
            title: Text(
              player == null
                  ? 'Гонка колесниц'
                  : 'Гонка колесниц · ${_raceTitle.isEmpty ? player.begin.raceId : _raceTitle}',
              style: Theme.of(context).textTheme.titleMedium,
            ),
            actions: [
              IconButton(
                tooltip: _dark ? 'Светлая тема' : 'Тёмная тема',
                icon: Icon(_dark ? Icons.light_mode : Icons.dark_mode),
                onPressed: _toggleTheme,
              ),
            ],
          ),
          body: player == null || names == null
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
                            ),
                          ),
                          const VerticalDivider(width: 1),
                          Expanded(child: _map(player)),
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
                          SizedBox(width: 640, child: _controls(player, names)),
                        ],
                      ),
                    ),
                  ],
                ),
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

  Widget _map(PlayerController player) => LayoutBuilder(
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
      // Session lines first: at the same tick the race's start note comes
      // before what happened in it.
      for (final line in _sessionLog)
        if (line.tick <= shownTick || line.important) line,
      for (final effect in player.recording.effects)
        if (effect.tick <= shownTick)
          if (GameTexts.effect(effect, names.crew) case final text?)
            LogLine(effect.tick, text),
    ];
    // Stable: lines of one tick keep the order above.
    final indexed = [for (var i = 0; i < lines.length; i++) (i, lines[i])]
      ..sort((a, b) {
        final byTick = a.$2.tick.compareTo(b.$2.tick);
        return byTick != 0 ? byTick : a.$1.compareTo(b.$1);
      });
    lines
      ..clear()
      ..addAll([for (final (_, line) in indexed) line]);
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
    if (decision == null || _session.status != GameStatus.deciding) return;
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
    final decision = _decision;
    final stateText = switch (status) {
      GameStatus.ready => 'ждёт шага',
      GameStatus.deciding => 'ждёт решения',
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
                onPressed: ready ? _step : null,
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
                        '$n тиков (${(n / 10).toStringAsFixed(1)} с)',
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
                onPressed: ready ? _toDecision : null,
                child: const Text('До решения'),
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
            ],
          ),
          const SizedBox(height: 8),
          Expanded(
            child: SingleChildScrollView(
              child: Column(
                crossAxisAlignment: CrossAxisAlignment.start,
                children: [
                  if (playerCrew != null && status != GameStatus.finished) ...[
                    Text('Сигнал владельца', style: theme.textTheme.bodySmall),
                    const SizedBox(height: 2),
                    Wrap(
                      key: const Key('game-signals'),
                      spacing: 6,
                      runSpacing: 4,
                      children: [
                        for (final signal in OwnerSignal.values)
                          ActionChip(
                            key: Key('signal-${signal.name}'),
                            visualDensity: VisualDensity.compact,
                            label: Text(GameTexts.signal(signal)),
                            onPressed:
                                status == GameStatus.ready ||
                                    status == GameStatus.deciding
                                ? () => _signal(playerCrew, signal)
                                : null,
                          ),
                      ],
                    ),
                    const SizedBox(height: 6),
                  ],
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
                          Tooltip(
                            message: option.available
                                ? (option.utility == best
                                      ? 'Совет: так оценивает расчёт'
                                      : '')
                                : 'Недоступно: ${GameTexts.requirement(option.failed ?? '')}',
                            child: option.utility == best && option.available
                                ? FilledButton(
                                    key: Key('action-${option.actionId}'),
                                    style: _compact,
                                    onPressed: () => _act(decision, option),
                                    child: Text(
                                      '$number ${GameTexts.action(option.actionId)} · совет',
                                    ),
                                  )
                                : OutlinedButton(
                                    key: Key('action-${option.actionId}'),
                                    style: _compact,
                                    onPressed: option.available
                                        ? () => _act(decision, option)
                                        : null,
                                    child: Text(
                                      [
                                        ?number,
                                        GameTexts.action(option.actionId),
                                      ].join(' '),
                                    ),
                                  ),
                          ),
                      ],
                    ),
                    const SizedBox(height: 8),
                  ],
                  if (status == GameStatus.finished)
                    FilledButton.tonalIcon(
                      key: const Key('game-new-race'),
                      onPressed: _newRace,
                      icon: const Icon(Icons.replay),
                      label: const Text('Новый заезд'),
                    ),
                ],
              ),
            ),
          ),
        ],
      ),
    );
  }
}
