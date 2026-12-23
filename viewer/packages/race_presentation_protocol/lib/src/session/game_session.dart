import 'dart:async';
import 'dart:collection';
import 'dart:convert';
import 'dart:typed_data';

import '../frame_decoder.dart';
import '../frame_parser.dart';
import '../frames.dart';
import '../recording_view.dart';
import '../stream_reader.dart';
import 'session_messages.dart';

/// Where a game session stands, as the window sees it.
enum GameStatus {
  /// Waiting for session.hello.
  connecting,

  /// The roster is known; no race yet.
  idle,

  /// A command was sent and its final reply has not come yet.
  busy,

  /// A race waits for the next step.
  ready,

  /// A race waits for the player's action ([GameSession.pendingDecisions]).
  deciding,

  /// The race ended; a new one can start. A completed race has an
  /// [GameSession.outcome]; a faulted one has none ([GameSession.faulted]).
  finished,

  /// The host broke the protocol or its output failed ([GameSession.error]).
  failed,

  /// The host's output closed, or it accepted quit.
  closed,
}

/// The frames of one race, fed line by line from the session stream.
final class SessionRaceRecording implements RecordingView {
  SessionRaceRecording({int? memoryLimitBytes})
    : _builder = RecordingBuilder(memoryLimitBytes: memoryLimitBytes);

  final RecordingBuilder _builder;

  @override
  PresentationBegin? get begin => _builder.begin;
  @override
  List<PresentationSnapshot> get snapshots =>
      UnmodifiableListView(_builder.snapshots);
  @override
  List<PresentationEffect> get effects =>
      UnmodifiableListView(_builder.effects);
  @override
  PresentationEnd? get end => _builder.end;
  @override
  int get dropped => _builder.dropped;
  @override
  ProtocolException? get error => _builder.error;
  @override
  bool get live => _builder.open && _builder.end == null;
  @override
  bool get truncated => _builder.truncated;
  @override
  int get trimmed => _builder.trimmed;
  @override
  List<String> streamLines() => _builder.streamLines();

  bool _add(String line) => _builder.addLine(line);
  void _finish() => _builder.finish();
}

/// The window's side of race-session/1 (ADR-0020): reads the host's output,
/// keeps the state of the session and of the current race, and sends
/// commands. Pure Dart: the caller connects it to a process (or a test).
///
/// Every command gets exactly one final reply (session.paused,
/// session.accepted or session.rejected); [status] is [GameStatus.busy]
/// until it comes. Commands sent meanwhile are queued by the host and
/// answered in order.
final class GameSession {
  /// [output]: the host's stdout. [send]: writes one line (no newline) to the
  /// host's stdin. [memoryLimitBytes] bounds each race's frames as for a
  /// live recording.
  GameSession({
    required Stream<List<int>> output,
    required this._send,
    this.memoryLimitBytes,
  }) {
    _subscription = output.listen(
      _chunk,
      onError: (Object error) => _fail('host output failed: $error'),
      onDone: _done,
      cancelOnError: true,
    );
  }

  /// Session lines can be long (hello carries the roster).
  static const maxLineBytes = 16 * 1024 * 1024;

  final int? memoryLimitBytes;
  final void Function(String line) _send;
  final _decoder = FrameLineDecoder(maxFrameBytes: maxLineBytes);
  final _listeners = <void Function()>[];
  final _messages = StreamController<SessionMessage>.broadcast(sync: true);
  StreamSubscription<List<int>>? _subscription;

  SessionHello? _hello;
  SessionStarted? _started;
  SessionRaceRecording? _race;
  final _pending = <SessionDecision>[];
  SessionPaused? _paused;
  SessionOutcome? _outcome;
  SessionRejected? _lastRejection;
  String? _error;
  bool _closed = false;
  bool _quit = false; // The host accepted quit.
  // Commands sent whose final reply has not come: the host answers in order.
  final _sent = ListQueue<SessionCommand>();

  /// Every session message, as it arrives.
  Stream<SessionMessage> get messages => _messages.stream;

  SessionHello? get hello => _hello;
  RosterSummary? get roster => _hello?.roster;

  /// The current race, or the last one after it ended.
  SessionStarted? get started => _started;
  SessionRaceRecording? get race => _race;
  List<SessionDecision> get pendingDecisions => UnmodifiableListView(_pending);
  SessionPaused? get paused => _paused;
  SessionOutcome? get outcome => _outcome;

  /// The refusal of the last command answered; null once a later command is
  /// answered without one.
  SessionRejected? get lastRejection => _lastRejection;

  /// The current (last) race ended in a fault (no outcome).
  bool get faulted => _paused?.reason == PauseReason.faulted;
  String? get error => _error;

  /// Commands sent whose final reply has not come yet.
  int get inFlight => _sent.length;

  /// The tick the host last paused at.
  int? get tick => _paused?.tick;

  GameStatus get status {
    if (_error != null) return GameStatus.failed;
    if (_closed || _quit) return GameStatus.closed;
    if (_hello == null) return GameStatus.connecting;
    if (_sent.isNotEmpty) return GameStatus.busy;
    if (_started == null) return GameStatus.idle;
    if (_outcome != null || _race?.end != null) return GameStatus.finished;
    if (_pending.isNotEmpty) return GameStatus.deciding;
    return GameStatus.ready;
  }

  void addListener(void Function() listener) => _listeners.add(listener);
  void removeListener(void Function() listener) => _listeners.remove(listener);

  /// Sends a command. Throws [StateError] once the session failed or closed.
  void send(SessionCommand command) {
    if (_error != null || _closed || _quit) {
      throw StateError('the session is ${status.name}');
    }
    _sent.add(command);
    try {
      _send(command.encode());
    } on Object catch (failure) {
      // The host's input is gone: no reply will come.
      _fail('cannot send ${command.name}: $failure');
      return;
    }
    _notify();
  }

  void start(Map<String, Object?> setup) => send(StartCommand(setup));

  /// Runs [ticks] ticks, or the host's default step.
  void step([int? ticks]) =>
      send(StepCommand(ticks ?? _hello?.stepTicks ?? 10));
  void act(String crewId, String actionId) =>
      send(ActionCommand(crewId, actionId));
  void signal(String crewId, OwnerSignal signal) =>
      send(SignalCommand(crewId, signal));
  void quit() => send(const QuitCommand());

  /// Stops reading the host's output (the host is not told; send quit first).
  Future<void> close() async {
    await _subscription?.cancel();
    _subscription = null;
    _race?._finish();
    _closed = true;
    await _messages.close();
    _notify();
  }

  void _chunk(List<int> chunk) {
    if (_error != null) return;
    try {
      _decoder.addChunk(
        chunk is Uint8List ? chunk : Uint8List.fromList(chunk),
        onLine: _line,
      );
    } on FrameTooLargeException catch (failure) {
      _fail(failure.toString());
    } on FormatException catch (failure) {
      _fail('not UTF-8: ${failure.message}');
    } on SessionProtocolException catch (failure) {
      _fail(failure.message);
    } on Object catch (failure) {
      // Anything else is a bug on one side; never leave the window waiting.
      _fail('cannot read the host output: $failure');
    }
    _notify();
  }

  void _line(String line) {
    if (_error != null || line.trim().isEmpty) return;
    final Object? decoded;
    try {
      decoded = jsonDecode(line);
    } on FormatException catch (failure) {
      throw SessionProtocolException('a line is not JSON: ${failure.message}');
    }
    if (decoded is! Map<String, Object?>) {
      throw const SessionProtocolException('a line is not a JSON object');
    }
    final kind = decoded['kind'];
    if (!isSessionKind(kind)) {
      _frame(line, kind);
      return;
    }
    final message = parseSessionMessage(decoded);
    if (_hello == null && message is! SessionHello) {
      throw const SessionProtocolException(
        'the first line must be session.hello',
      );
    }
    if (_hello != null && message is SessionHello) {
      throw const SessionProtocolException('a second session.hello');
    }
    switch (message) {
      case SessionHello():
        _hello = message;
      case SessionStarted():
        if (_sent.isEmpty || _sent.first is! StartCommand) {
          throw const SessionProtocolException(
            'a race started without a start',
          );
        }
        _race?._finish();
        _started = message;
        _race = SessionRaceRecording(memoryLimitBytes: memoryLimitBytes);
        _pending.clear();
        _outcome = null;
        _paused = null;
      case SessionDecision():
        _pending
          ..removeWhere((d) => d.crewId == message.crewId)
          ..add(message);
      case SessionPaused():
        final command = _reply();
        _lastRejection = null;
        if (command is! StepCommand && command is! StartCommand) {
          throw SessionProtocolException('paused after ${command.name}');
        }
        _paused = message;
        if (message.reason != PauseReason.decision) _pending.clear();
      case SessionAccepted():
        final command = _reply(message.cmd);
        _lastRejection = null;
        if (command is QuitCommand) _quit = true;
        // The answered decision is done; the host resumes on the next step.
        if (command is ActionCommand) {
          _pending.removeWhere((d) => d.crewId == command.crewId);
        }
      case SessionRejected():
        _reply(message.cmd);
        _lastRejection = message;
      case SessionOutcome():
        _outcome = message;
    }
    _messages.add(message);
  }

  /// The command a final reply answers: the oldest one sent. A reply naming
  /// another command means the two sides disagree (a line the host could not
  /// read is answered as "unknown").
  SessionCommand _reply([String? cmd]) {
    if (_sent.isEmpty) {
      throw const SessionProtocolException('a reply to no command');
    }
    final command = _sent.removeFirst();
    if (cmd != null && cmd != command.name && cmd != 'unknown') {
      throw SessionProtocolException(
        'a reply to $cmd while ${command.name} waits',
      );
    }
    return command;
  }

  void _frame(String line, Object? kind) {
    if (kind is! String) {
      throw const SessionProtocolException('a line without a kind');
    }
    final race = _race;
    if (race == null || (kind == 'begin' && race.begin != null)) {
      throw SessionProtocolException('a $kind frame outside a race');
    }
    if (!race._add(line)) {
      final problem = race.error;
      throw SessionProtocolException(
        'race stream: ${problem?.message ?? 'a frame after end'}',
      );
    }
  }

  void _fail(String message) {
    _error ??= message;
    _race?._finish();
    unawaited(_subscription?.cancel());
    _notify();
  }

  void _done() {
    if (_error == null && _decoder.bufferedBytes > 0) {
      _fail('the host output ended inside a line');
    }
    _race?._finish();
    _closed = true;
    _notify();
  }

  void _notify() {
    for (final listener in List.of(_listeners)) {
      listener();
    }
  }
}
