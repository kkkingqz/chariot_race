import 'dart:io';

import 'package:flutter_test/flutter_test.dart';
import 'package:race_vector_prepare/race_vector_prepare.dart';

import 'test_support.dart';

void main() {
  test('bundled symbols are byte copies of viewer/design/symbols', () {
    for (final folder in GlyphIds.folders) {
      final design = Directory('$designSymbols/$folder')
          .listSync()
          .whereType<File>()
          .where((f) => f.path.endsWith('.svg'))
          .toList();
      final bundled = Directory('assets/symbols/$folder')
          .listSync()
          .whereType<File>()
          .toList();
      expect(
        bundled.map((f) => f.uri.pathSegments.last).toSet(),
        design.map((f) => f.uri.pathSegments.last).toSet(),
        reason: folder,
      );
      for (final file in design) {
        final copy = File(
          'assets/symbols/$folder/${file.uri.pathSegments.last}',
        );
        expect(
          copy.readAsBytesSync(),
          file.readAsBytesSync(),
          reason: copy.path,
        );
      }
    }
  });

  test('bundled demo is the golden stream of race-cli present-demo', () {
    expect(
      File('assets/demo/scripted_demo.jsonl').readAsBytesSync(),
      File(goldenStream).readAsBytesSync(),
    );
  });
}
