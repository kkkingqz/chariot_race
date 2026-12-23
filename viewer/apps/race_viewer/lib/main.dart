import 'dart:async';
import 'dart:io';

import 'package:file_selector/file_selector.dart';
import 'package:flutter/services.dart';
import 'package:flutter/widgets.dart';
import 'package:race_presentation_protocol/race_presentation_protocol.dart';
import 'package:race_presentation_protocol/race_session.dart';
import 'package:race_vector_prepare/race_vector_prepare.dart';

import 'app.dart';
import 'content/asset_content.dart';
import 'game/game_app.dart';
import 'game/quick_setup.dart';

/// race_viewer                         bundled demo race (oval_race.jsonl)
/// race_viewer `stream.jsonl`          a recorded stream
/// race_viewer --stdin                 live: frames from standard input
/// race_viewer --run `host` `args...`  live: starts the host, reads its stdout
/// race_viewer --game `host` `args...` the game window (G4, G5): starts a game
///                                     host (`race-cli serve <roster> ...`); the
///                                     race is chosen in the pre-start window
/// race_viewer --game --quick ...      the same, the race chosen without asking
///
/// The viewer only reads and draws. Closing it stops reading; the host keeps
/// its race (ADR-0005, ADR-0006). A source that cannot be opened is shown as
/// a message in the window, never as a crash.
Future<void> main(List<String> args) async {
  WidgetsFlutterBinding.ensureInitialized();
  final glyphs = await loadArenaGlyphs(rootBundle);
  if (args.isNotEmpty && args.first == '--game') {
    runApp(await openGame(args.sublist(1), glyphs));
    return;
  }
  final source = await openSource(args, demo: () => rootBundle.load(demoAsset));
  runApp(
    RaceViewerApp(
      recording: source.recording,
      sourceName: source.name,
      sourceProblem: source.problem,
      hostExit: source.hostExit,
      glyphs: glyphs,
      openStream: _openStream,
      saveStream: _saveStream,
    ),
  );
}

/// What the viewer shows: a recording, or why there is none.
final class ViewerSource {
  const ViewerSource(this.name, this.recording, {this.problem, this.hostExit});

  ViewerSource.failed(this.name, String this.problem)
    : recording = PresentationRecording.fromLines(const []),
      hostExit = null;

  final String name;
  final RecordingView recording;

  /// Set when the source could not be opened; [recording] is then empty.
  final String? problem;

  /// Exit code of a host started with --run.
  final Future<int>? hostExit;
}

const usage =
    'race_viewer [stream.jsonl | --stdin | --run <host> [args...] | --game [--quick] <host> [args...]]';

/// Starts the game host and returns the game window, or a window that says
/// why the host could not start.
Future<Widget> openGame(List<String> args, GlyphCatalog glyphs) async {
  Widget failed(String text) => RaceViewerApp(
    recording: PresentationRecording.fromLines(const []),
    sourceName: '--game',
    sourceProblem: text,
    glyphs: glyphs,
  );
  final quick = args.isNotEmpty && args.first == '--quick';
  if (quick) args = args.sublist(1);
  if (args.isEmpty) return failed('Не указан хост игры. $usage');
  final Process process;
  try {
    process = await Process.start(args.first, args.sublist(1));
  } on ProcessException catch (error) {
    return failed('Не удалось запустить ${args.first}: ${error.message}');
  }
  process.stderr.listen(stderr.add, onError: (Object _) {});
  // Writing to a host that has gone fails; the session shows it as closed.
  unawaited(process.stdin.done.catchError((Object _) {}));
  final session = GameSession(
    output: process.stdout,
    send: process.stdin.writeln,
  );
  return GameApp(
    session: session,
    glyphs: glyphs,
    hostExit: process.exitCode,
    chooseSetup: quick
        ? (roster, race) => quickSetup(
            roster,
            seed: DateTime.now().millisecondsSinceEpoch % 1000000,
          )
        : null,
  );
}

/// Memory a live recording may take before its oldest frames are let go
/// (owner, 2026-12-22): 2000 MiB, estimated from the stream bytes kept.
const liveMemoryLimitBytes = 2000 * 1024 * 1024;

/// Opens the source named on the command line. Never throws: failures come
/// back as [ViewerSource.problem].
Future<ViewerSource> openSource(
  List<String> args, {
  required Future<ByteData> Function() demo,
}) async {
  if (args.isEmpty) {
    try {
      final bytes = await demo();
      return ViewerSource(
        'oval_race.jsonl',
        PresentationRecording.fromBytes(bytes.buffer.asUint8List()),
      );
    } on Exception catch (error) {
      return ViewerSource.failed('demo', 'Демо-поток не загрузился: $error');
    }
  }
  if (args.first == '--stdin') {
    return ViewerSource(
      'stdin',
      LiveRecording.listen(stdin, memoryLimitBytes: liveMemoryLimitBytes),
    );
  }
  if (args.first == '--run') {
    if (args.length < 2) {
      return ViewerSource.failed('--run', 'Не указан хост. $usage');
    }
    final host = args[1];
    final name =
        '${host.split(Platform.pathSeparator).last} '
                '${args.sublist(2).join(' ')}'
            .trim();
    try {
      final process = await Process.start(host, args.sublist(2));
      // The host's diagnostics go to our stderr, which stays open after the
      // host ends; its stdout carries only frames.
      process.stderr.listen(stderr.add, onError: (Object _) {});
      return ViewerSource(
        name,
        LiveRecording.listen(
          process.stdout,
          memoryLimitBytes: liveMemoryLimitBytes,
        ),
        hostExit: process.exitCode,
      );
    } on ProcessException catch (error) {
      return ViewerSource.failed(
        name,
        'Не удалось запустить $host: ${error.message}',
      );
    }
  }
  if (args.first.startsWith('-')) {
    return ViewerSource.failed(args.first, 'Неизвестный ключ. $usage');
  }
  final path = args.first;
  final name = path.split(Platform.pathSeparator).last;
  try {
    return ViewerSource(
      name,
      PresentationRecording.fromBytes(await File(path).readAsBytes()),
    );
  } on FileSystemException catch (error) {
    return ViewerSource.failed(
      name,
      'Файл не открывается: $path (${error.osError?.message ?? error.message})',
    );
  }
}

Future<(String, List<int>)?> _openStream() async {
  const group = XTypeGroup(
    label: 'race-presentation',
    extensions: ['jsonl', 'json', 'txt'],
  );
  final file = await openFile(acceptedTypeGroups: [group]);
  if (file == null) return null;
  return (file.name, await file.readAsBytes());
}

Future<String?> _saveStream(String suggestedName, List<String> lines) async {
  const group = XTypeGroup(label: 'race-presentation', extensions: ['jsonl']);
  final location = await getSaveLocation(
    suggestedName: suggestedName,
    acceptedTypeGroups: [group],
  );
  if (location == null) return null;
  // Line by line, flushed every few thousand lines: the whole stream (up to
  // the live memory limit) is never copied into one string, and the window
  // keeps drawing while the file is written.
  final sink = File(location.path).openWrite();
  try {
    for (var i = 0; i < lines.length; i++) {
      sink.writeln(lines[i]);
      if (i % 2000 == 1999) await sink.flush();
    }
    await sink.flush();
  } finally {
    await sink.close();
  }
  return location.path;
}
