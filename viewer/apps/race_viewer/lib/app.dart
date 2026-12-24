import 'dart:async';

import 'package:flutter/gestures.dart';
import 'package:flutter/scheduler.dart';
import 'package:flutter/services.dart';
import 'package:material_ui/material_ui.dart';
import 'package:race_presentation_protocol/race_presentation_protocol.dart';
import 'package:race_vector_prepare/race_vector_prepare.dart';

import 'debug/debug_panel.dart';
import 'game/section_legend.dart';
import 'painter/prepared_frame_painter.dart';
import 'painter/view_camera.dart';
import 'player/player_controller.dart';

/// Reads the bytes of a stream chosen by the user, or null if cancelled.
typedef OpenStream = Future<(String name, List<int> bytes)?> Function();

/// Saves the frames kept as a stream file, one line after another; returns
/// where it went, or null when the user cancelled.
typedef SaveStream = Future<String?> Function(
  String suggestedName,
  List<String> lines,
);

class RaceViewerApp extends StatelessWidget {
  RaceViewerApp({
    super.key,
    required this.recording,
    required this.sourceName,
    required this.glyphs,
    this.sourceProblem,
    this.hostExit,
    this.openStream,
    this.saveStream,
    ValueNotifier<bool>? darkMode,
  }) : darkMode = darkMode ?? _defaultDark;

  static final _defaultDark = ValueNotifier<bool>(false);

  final RecordingView recording;
  final String sourceName;
  final GlyphCatalog glyphs;
  final OpenStream? openStream;
  final SaveStream? saveStream;

  /// Why the source given at start could not be opened, if it could not.
  final String? sourceProblem;

  /// Exit code of a host the viewer started (--run).
  final Future<int>? hostExit;

  /// Light or dark: switches the window and the Arena tokens together.
  final ValueNotifier<bool> darkMode;

  @override
  Widget build(BuildContext context) => ValueListenableBuilder<bool>(
    valueListenable: darkMode,
    builder: (context, dark, _) => MaterialApp(
      title: 'Chariot race viewer',
      debugShowCheckedModeBanner: false,
      themeMode: dark ? ThemeMode.dark : ThemeMode.light,
      theme: ThemeData(
        useMaterial3: true,
        colorSchemeSeed: const Color(0xFFB07D14),
      ),
      darkTheme: ThemeData(
        useMaterial3: true,
        brightness: Brightness.dark,
        colorSchemeSeed: const Color(0xFFB07D14),
      ),
      home: ViewerScreen(
        recording: recording,
        sourceName: sourceName,
        glyphs: glyphs,
        sourceProblem: sourceProblem,
        hostExit: hostExit,
        openStream: openStream,
        saveStream: saveStream,
        darkMode: darkMode,
      ),
    ),
  );
}

class ViewerScreen extends StatefulWidget {
  const ViewerScreen({
    super.key,
    required this.recording,
    required this.sourceName,
    required this.glyphs,
    required this.darkMode,
    this.sourceProblem,
    this.hostExit,
    this.openStream,
    this.saveStream,
  });

  final RecordingView recording;
  final String sourceName;
  final GlyphCatalog glyphs;
  final String? sourceProblem;
  final Future<int>? hostExit;
  final OpenStream? openStream;
  final SaveStream? saveStream;
  final ValueNotifier<bool> darkMode;

  @override
  State<ViewerScreen> createState() => _ViewerScreenState();
}

class _ViewerScreenState extends State<ViewerScreen>
    with SingleTickerProviderStateMixin {
  late RecordingView _recording = widget.recording;
  late String _sourceName = widget.sourceName;
  late String? _sourceProblem = widget.sourceProblem;
  int? _hostExitCode;
  PlayerController? _player;
  late final Ticker _ticker;
  Duration _lastElapsed = Duration.zero;
  ViewCamera? _camera;
  bool _showDebug = false;
  bool get _debugScope => _recording.begin?.scope == Scope.debug;
  Size _viewport = Size.zero;
  bool get _dark => widget.darkMode.value;

  @override
  void initState() {
    super.initState();
    _ticker = createTicker(_onTick);
    _load(_recording, _sourceName, problem: _sourceProblem);
    final hostExit = widget.hostExit;
    if (hostExit != null) {
      final started = _recording;
      unawaited(
        hostExit.then((code) {
          // The code belongs to the host's stream; a file opened since then
          // is another source.
          if (mounted && identical(_recording, started)) {
            setState(() => _hostExitCode = code);
          }
        }),
      );
    }
  }

  void _load(RecordingView recording, String name, {String? problem}) {
    _player?.dispose();
    _player = null;
    final previous = _recording;
    if (previous is LiveRecording) {
      previous.removeListener(_recordingGrew);
      if (!identical(previous, recording)) unawaited(previous.close());
    }
    _recording = recording;
    _sourceName = name;
    _sourceProblem = problem;
    _hostExitCode = null;
    _camera = null;
    if (recording is LiveRecording) recording.addListener(_recordingGrew);
    _ensurePlayer();
    _syncTicker();
  }

  /// A player needs begin and one snapshot; a live stream may not have them yet.
  void _ensurePlayer() {
    if (_player != null ||
        _recording.begin == null ||
        _recording.snapshots.isEmpty) {
      return;
    }
    _player = PlayerController(_recording, _content)..addListener(_changed);
    if (_recording.live) _player!.play();
    _syncTicker();
  }

  /// The ticker runs only while playback moves, so an idle viewer draws
  /// nothing.
  void _syncTicker() {
    final playing = _player?.playing ?? false;
    if (playing && !_ticker.isActive) {
      _lastElapsed = Duration.zero;
      _ticker.start();
    } else if (!playing && _ticker.isActive) {
      _ticker.stop();
    }
  }

  void _recordingGrew() {
    if (!mounted) return;
    setState(() {
      _ensurePlayer();
      _player?.recordingChanged();
    });
  }

  VectorContent get _content => VectorContent(
    theme: _dark ? RaceTheme.arenaDark : RaceTheme.arenaLight,
    glyphs: widget.glyphs,
  );

  void _toggleDebug() {
    if (!_debugScope) return;
    setState(() => _showDebug = !_showDebug);
  }

  void _changed() => setState(_syncTicker);

  void _onTick(Duration elapsed) {
    final delta = elapsed - _lastElapsed;
    _lastElapsed = elapsed;
    _player?.advance(delta);
  }

  @override
  void dispose() {
    _ticker.dispose();
    _player?.dispose();
    final recording = _recording;
    if (recording is LiveRecording) {
      recording.removeListener(_recordingGrew);
      // Stops reading only; the race host plays on (ADR-0005).
      unawaited(recording.close());
    }
    super.dispose();
  }

  Future<void> _open() async {
    final open = widget.openStream;
    if (open == null) return;
    final (String, List<int>)? chosen;
    try {
      chosen = await open();
    } on Exception catch (error) {
      if (!mounted) return;
      setState(
        () => _load(
          PresentationRecording.fromLines(const []),
          'файл',
          problem: 'Файл не открывается: $error',
        ),
      );
      return;
    }
    if (chosen == null || !mounted) return;
    final (name, bytes) = chosen;
    setState(() => _load(PresentationRecording.fromBytes(bytes), name));
  }

  /// "Save to disk": writes the frames kept so far, live or not (owner,
  /// 2026-12-22).
  Future<void> _save() async {
    final save = widget.saveStream;
    if (save == null || _recording.begin == null) return;
    final raceId = _recording.begin!.raceId.replaceAll(
      RegExp(r'[^A-Za-z0-9._-]'),
      '_',
    );
    String? where;
    try {
      where = await save('$raceId.jsonl', _recording.streamLines());
    } on Exception catch (error) {
      _tell('Не сохранено: $error');
      return;
    }
    if (where != null) _tell('Сохранено: $where');
  }

  void _tell(String message) {
    if (!mounted) return;
    ScaffoldMessenger.of(context)
        .showSnackBar(SnackBar(content: Text(message)));
  }

  void _toggleTheme() {
    setState(() {
      widget.darkMode.value = !_dark;
      _player?.content = _content;
    });
  }

  @override
  Widget build(BuildContext context) {
    final player = _player;
    return CallbackShortcuts(
      bindings: {
        const SingleActivator(LogicalKeyboardKey.space): () =>
            player?.togglePlay(),
        const SingleActivator(LogicalKeyboardKey.arrowRight): () =>
            player?.step(1),
        const SingleActivator(LogicalKeyboardKey.arrowLeft): () =>
            player?.step(-1),
        const SingleActivator(LogicalKeyboardKey.keyF): () =>
            setState(() => _camera = null),
        const SingleActivator(LogicalKeyboardKey.keyD): _toggleDebug,
      },
      child: Focus(
        autofocus: true,
        child: Scaffold(
          appBar: AppBar(
            title: Text(
              '$_sourceName${player == null ? '' : ' · ${player.begin.raceId}'}',
            ),
            actions: [
              if (widget.openStream != null)
                IconButton(
                  tooltip: 'Открыть поток (.jsonl)',
                  icon: const Icon(Icons.folder_open),
                  onPressed: _open,
                ),
              if (widget.saveStream != null && player != null)
                IconButton(
                  key: const Key('save'),
                  tooltip: 'Сохранить на диск (.jsonl)',
                  icon: const Icon(Icons.save_alt),
                  onPressed: _save,
                ),
              if (_debugScope)
                IconButton(
                  key: const Key('debug'),
                  tooltip: _showDebug
                      ? 'Скрыть отладочные значения (D)'
                      : 'Показать отладочные значения (D)',
                  isSelected: _showDebug,
                  icon: const Icon(Icons.bug_report_outlined),
                  selectedIcon: const Icon(Icons.bug_report),
                  onPressed: _toggleDebug,
                ),
              IconButton(
                tooltip: 'Вписать в окно (F)',
                icon: const Icon(Icons.fit_screen),
                onPressed: () => setState(() => _camera = null),
              ),
              IconButton(
                tooltip: _dark ? 'Светлая тема' : 'Тёмная тема',
                icon: Icon(_dark ? Icons.light_mode : Icons.dark_mode),
                onPressed: _toggleTheme,
              ),
            ],
          ),
          body: player == null
              ? _problem()
              : Stack(
                  children: [
                    Positioned.fill(child: _viewer(player)),
                    // H5 (ADR-0027): what the section colours mean.
                    Positioned(
                      left: 6,
                      bottom: 6,
                      right: 6,
                      child: MapLegend(
                        kinds: player.begin.track.sections.map((s) => s.kind),
                        theme: _content.theme,
                      ),
                    ),
                    if (_showDebug && _debugScope)
                      Positioned(
                        top: 8,
                        right: 8,
                        child: DebugPanel(snapshot: player.snapshot),
                      ),
                  ],
                ),
          bottomNavigationBar: player == null ? null : _controls(player),
        ),
      ),
    );
  }

  Widget _problem() {
    final error = _recording.error;
    final exit = _hostExitCode;
    final text = _sourceProblem != null
        ? _sourceProblem!
        : error != null
        ? 'Поток не читается: ${error.code.wire}${error.field.isEmpty ? '' : ' (${error.field})'}: ${error.message}'
        : _recording.live
        ? 'Жду первые кадры потока…'
        : exit != null && exit != 0
        ? 'Хост завершился с кодом $exit, не прислав снимков.'
        : 'В потоке нет снимков.';
    return Center(
      child: Padding(padding: const EdgeInsets.all(24), child: Text(text)),
    );
  }

  Widget _viewer(PlayerController player) => LayoutBuilder(
    builder: (context, constraints) {
      final frame = player.frame;
      final size = constraints.biggest;
      if (_camera == null || size != _viewport) {
        _viewport = size;
        _camera ??= ViewCamera.fit(frame.bounds, size);
      }
      final camera = _camera!;
      return Listener(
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
              size: size,
              painter: PreparedFramePainter(frame, camera),
            ),
          ),
        ),
      );
    },
  );

  Widget _controls(PlayerController player) {
    final snapshot = player.snapshot;
    final status = switch (snapshot.status) {
      SessionStatus.ready => 'готов',
      SessionStatus.running => 'идёт',
      SessionStatus.waitingForInput => 'ждёт ввода',
      SessionStatus.completed => 'завершён',
      SessionStatus.faulted => 'сбой',
      SessionStatus.aborted => 'прерван',
    };
    final error = _recording.error;
    final notes = [
      if (_recording.truncated) 'поток оборван',
      if (error != null) 'ошибка потока: ${error.code.wire}',
      if (_recording.dropped > 0) 'отброшено кадров: ${_recording.dropped}',
      if (_recording.trimmed > 0)
        'отпущено старых кадров: ${_recording.trimmed}',
      if (_hostExitCode case final code? when code != 0) 'хост: код $code',
    ];
    return SafeArea(
      child: Container(
        height: 56,
        padding: const EdgeInsets.fromLTRB(8, 0, 16, 0),
        child: Row(
          children: [
            IconButton(
              tooltip: 'Предыдущий снимок (←)',
              icon: const Icon(Icons.skip_previous),
              onPressed: () => player.step(-1),
            ),
            IconButton(
              key: const Key('play'),
              tooltip: player.playing ? 'Пауза (пробел)' : 'Играть (пробел)',
              icon: Icon(player.playing ? Icons.pause : Icons.play_arrow),
              onPressed: player.togglePlay,
            ),
            IconButton(
              key: const Key('step'),
              tooltip: 'Следующий снимок (→)',
              icon: const Icon(Icons.skip_next),
              onPressed: () => player.step(1),
            ),
            PopupMenuButton<double>(
              tooltip: 'Скорость',
              initialValue: player.speed,
              onSelected: (value) => player.speed = value,
              itemBuilder: (context) => [
                for (final s in const [0.25, 0.5, 1.0, 2.0, 4.0, 8.0])
                  PopupMenuItem(value: s, child: Text('×$s')),
              ],
              child: Padding(
                padding: const EdgeInsets.symmetric(horizontal: 8),
                child: Text('×${player.speed}'),
              ),
            ),
            Expanded(
              child: Slider(
                min: player.firstTick.toDouble(),
                max: player.lastTick.toDouble(),
                value: player.tick,
                onChanged: player.seek,
              ),
            ),
            if (player.live)
              Padding(
                padding: const EdgeInsets.only(right: 12),
                child: ActionChip(
                  key: const Key('live'),
                  avatar: const Icon(
                    Icons.circle,
                    color: Color(0xFFC5221F),
                    size: 12,
                  ),
                  label: Text(player.followingLive ? 'в эфире' : 'к эфиру'),
                  tooltip: 'Перейти к последним кадрам',
                  onPressed: player.goLive,
                ),
              ),
            Text(
              key: const Key('clock'),
              '${player.seconds.toStringAsFixed(1)} с · тик ${snapshot.tick} · $status'
              '${notes.isEmpty ? '' : ' · ${notes.join(', ')}'}',
            ),
          ],
        ),
      ),
    );
  }
}
