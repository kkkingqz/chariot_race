import 'dart:io';

import 'package:flutter/services.dart';
import 'package:race_presentation_protocol/race_presentation_protocol.dart';
import 'package:race_vector_prepare/race_vector_prepare.dart';

/// Tests run from apps/race_viewer.
const designSymbols = '../../design/symbols';
const goldenStream = '../../../fixtures/presentation/scripted_demo.jsonl';

/// A real race written by `race-cli present` (stage V6, debug scope).
const raceStream = '../../../fixtures/presentation/oval_race.jsonl';

PresentationRecording loadDemo() =>
    PresentationRecording.fromLines(File(goldenStream).readAsLinesSync());

PresentationRecording loadRace() =>
    PresentationRecording.fromBytes(File(raceStream).readAsBytesSync());

GlyphCatalog loadArenaFromDesign() => GlyphCatalog.fromSvg({
  for (final folder in GlyphIds.folders)
    for (final file in Directory(
      '$designSymbols/$folder',
    ).listSync().whereType<File>())
      if (file.path.endsWith('.svg'))
        GlyphIds.forAsset(folder, file.uri.pathSegments.last): file
            .readAsStringSync(),
});

/// Loads the bundled Inter font so text renders the same as in the app.
Future<void> loadInter() async {
  final bytes = File('assets/fonts/Inter-Medium.ttf').readAsBytesSync();
  final loader = FontLoader('Inter')
    ..addFont(Future.value(ByteData.sublistView(bytes)));
  await loader.load();
}
