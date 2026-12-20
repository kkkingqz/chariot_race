# Borrowed code

Владелец разрешил копировать из wspinger всё, что нужно для реализации (2026-12-20). Скопировано:

| Файл здесь | Источник в wspinger | Что изменено |
|---|---|---|
| `packages/race_presentation_protocol/lib/src/frame_decoder.dart` | `packages/wspinger_ipc/lib/src/frame_decoder.dart` | Имена, предел кадра 1 МиБ, комментарии на английском; алгоритм тот же |
| `packages/race_vector_prepare/lib/src/glyph_catalog.dart` | `apps/wspinger_app/lib/map/map_glyphs.dart` | Разбор в команды пути на чистом Dart вместо `dart:ui` Path |
| `analysis_options.yaml` | `analysis_options.yaml` | Комментарии |
| Значения нейтральной темы `RaceTheme.schematicLight` | `design/tokens/StateColors.md` | Только цвета карты |
