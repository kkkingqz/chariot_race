import 'dart:async';
import 'dart:io';

import 'package:file_selector/file_selector.dart';
import 'package:flutter/services.dart';
import 'package:flutter/widgets.dart';
import 'package:race_presentation_protocol/race_presentation_protocol.dart';

import 'app.dart';
import 'content/asset_content.dart';

/// race_viewer                         bundled scripted demo
/// race_viewer `stream.jsonl`          a recorded stream
/// race_viewer --stdin                 live: frames from standard input
/// race_viewer --run `host` `args...`  live: starts the host, reads its stdout
///
/// The viewer only reads and draws. Closing it stops reading; the host keeps
/// its race (ADR-0005, ADR-0006).
Future<void> main(List<String> args) async {
  WidgetsFlutterBinding.ensureInitialized();
  final glyphs = await loadArenaGlyphs(rootBundle);
  final (name, recording) = await _source(args);
  runApp(
    RaceViewerApp(
      recording: recording,
      sourceName: name,
      glyphs: glyphs,
      openStream: _openStream,
    ),
  );
}

Future<(String, RecordingView)> _source(List<String> args) async {
  if (args.isEmpty) {
    final text = await rootBundle.loadString(demoAsset);
    return (
      'scripted_demo.jsonl',
      PresentationRecording.fromLines(text.split('\n')),
    );
  }
  if (args.first == '--stdin') {
    return ('stdin', LiveRecording.listen(stdin));
  }
  if (args.first == '--run' && args.length >= 2) {
    final process = await Process.start(args[1], args.sublist(2));
    // The host's diagnostics go to our stderr; its stdout carries only frames.
    unawaited(process.stderr.pipe(stderr));
    final name = args[1].split(Platform.pathSeparator).last;
    return (
      '$name ${args.sublist(2).join(' ')}'.trim(),
      LiveRecording.listen(process.stdout),
    );
  }
  final text = await File(args.first).readAsString();
  return (
    args.first.split(Platform.pathSeparator).last,
    PresentationRecording.fromLines(text.split('\n')),
  );
}

Future<(String, String)?> _openStream() async {
  const group = XTypeGroup(
    label: 'race-presentation',
    extensions: ['jsonl', 'json', 'txt'],
  );
  final file = await openFile(acceptedTypeGroups: [group]);
  if (file == null) return null;
  return (file.name, await file.readAsString());
}
