# Borrowed code

Владелец разрешил копировать из wspinger всё, что нужно для реализации (2026-12-20). Скопировано:

| Файл здесь | Источник в wspinger | Что изменено |
|---|---|---|
| `packages/race_presentation_protocol/lib/src/frame_decoder.dart` | `packages/wspinger_ipc/lib/src/frame_decoder.dart` | Имена, предел кадра 1 МиБ, комментарии на английском; алгоритм тот же |
| `packages/race_vector_prepare/lib/src/glyph_catalog.dart` | `apps/wspinger_app/lib/map/map_glyphs.dart` | Разбор в команды пути на чистом Dart вместо `dart:ui` Path |
| `apps/race_viewer/lib/painter/view_camera.dart` | `apps/wspinger_app/lib/map/map_camera.dart` | Добавлено «вписать в окно», другие пределы масштаба |
| `apps/race_viewer/assets/fonts/Inter-Medium.ttf`, `Inter-OFL.txt` | `apps/wspinger_app/assets/fonts/` | Без изменений (лицензия SIL OFL) |
| `analysis_options.yaml` | `analysis_options.yaml` | Комментарии |

Стиль «Арена» (`design/`) нарисован в этом проекте; его нейтральные цвета (холст, подписи, цвета значков) взяты из `design/tokens/StateColors.md` wspinger, а формат символов — из `design/symbols/SymbolSpec.md` wspinger.
