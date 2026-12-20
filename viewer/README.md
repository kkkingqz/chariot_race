# Viewer (Flutter graphics backend)

Просмотрщик потока [race-presentation/1](../docs/contracts/PRESENTATION.md). Flutter здесь только рисует: заезд ведёт C++ ([ADR-0006](../docs/architecture/adr/0006-flutter-viewer-host.md)). CMake эту папку не собирает.

| Пакет | Что делает | Зависит от |
|---|---|---|
| `packages/race_presentation_protocol` | Кадры, декодер строк JSONL, читатель с правилами контракта, запись в память для повтора | — |
| `packages/race_prepared_frame` | Готовые операции рисования: путь, круг, глиф, текст. Единственный вход отрисовщика | — |
| `packages/race_vector_prepare` | Prepare: схематичная раскладка трассы, токены цвета, каталог SVG-глифов, `RacePreparer.prepare(snapshot) → PreparedFrame`, интерполяция для плавного показа | protocol, prepared_frame, `path_parsing`, `xml` |
| `apps/race_viewer` | Flutter-приложение: `CustomPainter` над `PreparedFrame`, камера, плеер (этап V4, ещё нет) | prepared_frame (+ glue) |

## Проверка

Нужен Dart SDK 3.14 (входит во Flutter 3.50.1).

```sh
cd viewer
dart pub get
dart format --output=none --set-exit-if-changed packages
dart analyze packages
(cd packages/race_presentation_protocol && dart test)
(cd packages/race_prepared_frame && dart test)
(cd packages/race_vector_prepare && dart test)
```

Тесты читают `../../../fixtures/presentation/scripted_demo.jsonl` — тот же golden-файл, что пишет `race-cli present-demo`.

## Соглашения
- Мир в метрах, ось y вниз, как на экране. Трасса проходится против часовой стрелки; положительное боковое смещение — наружу от поля.
- Раскладка трассы схематична и не авторитетна до появления геометрии в ядре (P2).
- Глифы — SVG в формате wspinger (`<path>` с `currentColor`); глиф экипажа нарисован носом вправо (+x) и поворачивается по ходу движения. ID: `chariot-1|2|4` или `chariot`, значки `badge-<id>` (16×16).
- Происхождение заимствованного кода — в [NOTICE.md](NOTICE.md).
