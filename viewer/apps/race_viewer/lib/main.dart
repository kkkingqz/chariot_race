import 'dart:io';

import 'package:file_selector/file_selector.dart';
import 'package:flutter/services.dart';
import 'package:flutter/widgets.dart';
import 'package:race_presentation_protocol/race_presentation_protocol.dart';

import 'app.dart';
import 'content/asset_content.dart';

/// race_viewer [stream.jsonl]
///
/// Without an argument the bundled scripted demo is shown. The viewer only
/// reads and draws; it never runs or changes a race (ADR-0006).
Future<void> main(List<String> args) async {
  WidgetsFlutterBinding.ensureInitialized();
  final glyphs = await loadArenaGlyphs(rootBundle);
  final String name;
  final String text;
  if (args.isNotEmpty) {
    name = args.first.split(Platform.pathSeparator).last;
    text = await File(args.first).readAsString();
  } else {
    name = 'scripted_demo.jsonl';
    text = await rootBundle.loadString(demoAsset);
  }
  runApp(
    RaceViewerApp(
      recording: PresentationRecording.fromLines(text.split('\n')),
      sourceName: name,
      glyphs: glyphs,
      openStream: _openStream,
    ),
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
