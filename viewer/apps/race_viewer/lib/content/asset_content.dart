import 'package:flutter/services.dart';
import 'package:race_vector_prepare/race_vector_prepare.dart';

const symbolsPrefix = 'assets/symbols/';
const demoAsset = 'assets/demo/scripted_demo.jsonl';

/// Loads the Arena symbol set bundled with the app into a glyph catalog.
Future<GlyphCatalog> loadArenaGlyphs(AssetBundle bundle) async {
  final manifest = await AssetManifest.loadFromAssetBundle(bundle);
  final svgById = <String, String>{};
  for (final key in manifest.listAssets()) {
    if (!key.startsWith(symbolsPrefix) || !key.endsWith('.svg')) continue;
    final parts = key.substring(symbolsPrefix.length).split('/');
    if (parts.length != 2 || !GlyphIds.folders.contains(parts[0])) continue;
    svgById[GlyphIds.forAsset(parts[0], parts[1])] = await bundle.loadString(
      key,
    );
  }
  return GlyphCatalog.fromSvg(svgById);
}
