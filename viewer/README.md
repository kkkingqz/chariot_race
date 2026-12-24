# Viewer (Flutter graphics backend)

Просмотрщик потока [race-presentation/1](../docs/contracts/PRESENTATION.md). Flutter здесь только рисует: заезд ведёт C++ ([ADR-0006](../docs/architecture/adr/0006-flutter-viewer-host.md)). CMake эту папку не собирает.

| Пакет | Что делает | Зависит от |
|---|---|---|
| `packages/race_presentation_protocol` | Кадры, декодер строк JSONL, читатель с правилами контракта, запись в память для повтора; сторона окна протокола сессии [race-session/1](../docs/contracts/SESSION.md) (`race_session.dart`: команды, сообщения, `GameSession`) | — |
| `packages/race_prepared_frame` | Готовые операции рисования: путь, круг, глиф, текст. Единственный вход отрисовщика | — |
| `packages/race_vector_prepare` | Prepare: схематичная раскладка трассы, токены цвета, каталог SVG-глифов, `RacePreparer.prepare(snapshot) → PreparedFrame`, интерполяция для плавного показа | protocol, prepared_frame, `path_parsing`, `xml` |
| `apps/race_viewer` | Flutter-приложение: отрисовщик (`lib/painter`, видит только `PreparedFrame`), камера, плеер, открытие файла | отрисовщик — только prepared_frame; плеер и `main` связывают остальное |
| `design/` | Стиль «Арена» (вариант C, выбран владельцем): символы SVG, токены цвета, проверка и превью | — |
| `tool/gen_arena_tokens.py` | Генерирует `arena_tokens.dart` из `design/tokens/RaceColors.md` | — |

## Запуск

Нужен Flutter 3.50.1 (Dart 3.14). Для сборки под Linux — ещё `clang`, `cmake`, `ninja`, `pkg-config` и `libgtk-3-dev`.

```sh
cd viewer
flutter pub get
cd apps/race_viewer
flutter run -d linux                      # встроенный заезд (fixtures/presentation/oval_race.jsonl)
flutter run -d linux -a path/to/race.jsonl
flutter run -d linux -a --run -a path/to/race-cli -a present-demo -a --pace -a 1   # живой режим
flutter build linux --release             # build/linux/x64/release/bundle/race_viewer
```

Свой поток: `race-cli present-demo --out demo.jsonl`, затем открыть его кнопкой с папкой или передать аргументом.

Живой режим (собранное приложение):

```sh
race_viewer --run path/to/race-cli present-demo --pace 1   # просмотрщик запускает CLI сам
path/to/race-cli present-demo --pace 1 | race_viewer --stdin
```

Пока поток идёт, воспроизведение держится на 1 секунду позади последнего снимка, чтобы следующий уже был под рукой. Метка «в эфире» значит, что просмотр идёт у края; «к эфиру» — кнопка, которая возвращает к нему. Если поток оборвался без кадра `end`, внизу появляется пометка об этом. Просмотрщик не останавливает хост, запущенный через `--run`: закрыв окно, он только перестаёт читать (ADR-0005). Закрытый просмотрщик не роняет CLI: тот перестаёт ждать между снимками, пишет `write_failed` в stderr и выходит с кодом 0. Если файл или хост не открываются, окно показывает причину; если хост, запущенный через `--run`, завершился с ошибкой, внизу виден его код.

Живая запись держится в памяти до 2000 МБ (оценка: впятеро больше байтов потока; замер на демо-заезде в сборке AOT дал около 4,8); дальше самые старые снимки и эффекты отпускаются, а внизу видно, сколько кадров ушло (ADR-0017). Кнопка «Сохранить на диск» в верхней панели записывает сохранённые кадры в `.jsonl` построчно (без копии всего потока в памяти), и просмотрщик открывает этот файл снова.

Управление: пробел — играть/пауза, ← → — соседний снимок, F — вписать в окно, D — панель отладки (только у потока со `scope: debug`), колесо — масштаб вокруг курсора, перетаскивание — сдвиг, кнопка темы переключает светлую и тёмную «Арену».

Настоящий заезд вживую (этап V6):

```sh
race_viewer --run path/to/race-cli present fixtures/lanes/oval_v5.json --policy utility --scope debug --pace 1
```

Повороты рисуются по радиусу дорожки 0 из потока, дорожки — как средние линии с шагом из потока, дорожки, которые секция закрывает, закрашены; у перестраивающегося экипажа пунктир показывает, куда он идёт. Панель отладки показывает по каждому экипажу дорожку, скорость и её предел, силы ведущего, последнее действие и флаги (заблокирован, потерял управление и т. п.).

## Игровое окно (G4)

```sh
race_viewer --game path/to/race-cli serve fixtures/roster/default_roster.json5 \
    --relations fixtures/roster/default_relations.json5 --rules fixtures/rules/baseline.json
```

Сначала открывается окно перед стартом (G5, [ADR-0022](../docs/architecture/adr/0022-pre-start-window.md)): тип гонки (1/2/4 лошади), трасса, круги, случай, экипажи (возница и лошади из списков, колесница из деталей), «Правлю я» у своего экипажа; у экипажа колесница из деталей — каркас, ходовая и сбруя (H2, [ADR-0024](../docs/architecture/adr/0024-chariots-from-parts.md)); трасса по умолчанию случайная, на вкладке «Трасса» видна её картинка и правятся участки (H1, [ADR-0023](../docs/architecture/adr/0023-tracks-from-sections.md)); на вкладке «Персонажи» (и кнопкой слева) у возниц и лошадей правятся мировоззрение, характеристики, навыки и черты на этот заезд (H3, [ADR-0025](../docs/architecture/adr/0025-character-model-and-editor.md)), а ниже — отношения к каждому в заезде: привязанность, доверие, признание от −3 до +3 из файла отношений (H4, [ADR-0026](../docs/architecture/adr/0026-relations-file.md)); у каждого типа участка на карте свой цвет, легенда — в углу карты и под картинкой трассы, подписей на самой карте нет (H5, [ADR-0027](../docs/architecture/adr/0027-section-colours-and-legend.md)); нажатие на экипаж в списке участников открывает поверх карты его карточку: заезд, детали колесницы, возница и лошади, у своего экипажа ещё силы, состояние и характер, у соперников это скрыто (H6, [ADR-0028](../docs/architecture/adr/0028-crew-card.md)); «Старт» запускает заезд, «Новый заезд» после финиша и «Выбор заезда» посреди заезда возвращают к выбору. С `--game --quick` заезд выбирается сам. Окно запускает игровой хост и говорит с ним по [race-session/1](../docs/contracts/SESSION.md) ([ADR-0020](../docs/architecture/adr/0020-game-session-channel.md), [ADR-0021](../docs/architecture/adr/0021-game-window.md)). Окно гонки из четырёх частей: слева участники (место по ходу заезда, круг, участок, отставание от лидера, скорость, значки), в середине карта (масштаб и сдвиг только у неё), справа своя колесница (дорожка, скорость, силы возницы и лошадей, снаряжение, страх и воля к победе — только у своего экипажа, режим `player`), внизу журнал и управление: шаг на N тиков (по умолчанию 10, меню рядом), «До решения» (шаги по 50 тиков, каждый следующий — когда картинка догнала; «Стоп» прерывает), скорость показа, выбор действия, когда вознице нужно решение (появляется, когда картинка дошла до этого тика), и сигналы владельца. Картинка плавно идёт по тикам шага и останавливается на последнем снимке. Новый заезд начинает новый журнал.

Клавиши (когда ни одна кнопка не держит фокус): Enter — шаг, а при решении — действие с пометкой «совет» (так его оценивает расчёт); 1–9 — открытое действие с этим номером; пробел — шаг; F — вписать трассу в окно; Esc — закрыть карточку экипажа (работает и при фокусе на кнопке).

## AppImage для Linux x64

```sh
tools/build_appimage.sh                    # out/appimage/RaceViewer-<версия>-x86_64.AppImage и .sha256
tools/build_appimage.sh --version 0.1.0    # своя метка версии в имени файла
```

Скрипт собирает `race-cli` (CMake, Release) и просмотрщик (`flutter build linux --release`), кладёт в AppDir бандл, `race-cli` и `fixtures/`, затем упаковывает его `appimagetool` 1.9.0. И `appimagetool`, и среда запуска AppImage (runtime) скачиваются и сверяются по sha256; runtime выходит только как сменяемая сборка `continuous`, поэтому, когда она обновится, проверка остановит сборку: тогда обновите `RUNTIME_SHA256` в скрипте или передайте свой файл через `--runtime-file`. `race-cli` собирается со статическим libstdc++. Кроме сборочных зависимостей выше нужны `curl` и `desktop-file-validate` (пакет `desktop-file-utils`). GTK 3 и glibc берутся из системы, поэтому образ запускается там, где glibc не старше, чем на машине сборки; для широкого охвата собирайте на старом дистрибутиве (например, Ubuntu 22.04).

```sh
./RaceViewer-*.AppImage                   # встроенная запись
./RaceViewer-*.AppImage race.jsonl        # свой поток
./RaceViewer-*.AppImage --live [pace]     # настоящий заезд вживую: встроенный race-cli на oval_v5 (трасса с неровным участком и препятствием)
./RaceViewer-*.AppImage --game            # игра: окно перед стартом, потом заезд против встроенного race-cli serve на тестовом составе (--quick — без выбора)
./RaceViewer-*.AppImage race-cli --help   # сам race-cli, без окна
```

Без FUSE (контейнеры, CI) образ запускается с `APPIMAGE_EXTRACT_AND_RUN=1`.

## Проверка

```sh
cd viewer
flutter pub get
python3 tool/gen_arena_tokens.py --check
python3 design/tools/build_previews.py --check
dart format --output=none --set-exit-if-changed packages apps
dart analyze packages apps
(cd packages/race_presentation_protocol && dart test)
(cd packages/race_prepared_frame && dart test)
(cd packages/race_vector_prepare && dart test)
(cd apps/race_viewer && flutter test)     # --update-goldens после намеренной правки картинки
```

Тесты читают `../../../fixtures/presentation/scripted_demo.jsonl` — тот же golden-файл, что пишет `race-cli present-demo`. Тест сессии играет целый заезд против настоящего `race-cli serve`, если он собран в `../build/race-cli` (или путь задан в `RACE_CLI`); иначе этот тест пропускается.

## Соглашения
- Мир в метрах, ось y вниз, как на экране. Трасса проходится против часовой стрелки; положительное боковое смещение — наружу от поля.
- Раскладка трассы схематична и не авторитетна до появления геометрии в ядре (P2).
- Глифы — SVG стиля «Арена» ([SymbolSpec](design/symbols/SymbolSpec.md)): `<path>` с `currentColor` и ролью `data-role`; Prepare переводит роль в цвет по [токенам](design/tokens/RaceColors.md). Глиф экипажа смотрит вправо (+x) и поворачивается по ходу движения. ID — имя файла: `chariot-biga`, `chariot-quadriga`, `chariot-single`, `chariot-wrecked`, `meta`, …; значки `badge-<id>`, эффекты `effect-<id>`.
- Цвет экипажа — партия цирка по порядку экипажей в `begin` (красные, синие, зелёные, белые). Поля партии в протоколе нет, правило не утверждено.
- `apps/race_viewer/assets/symbols` — копия `design/symbols`; тест следит, чтобы они совпадали. Символы пересоздаются `python3 design/tools/arena_assets.py design`.
- Происхождение заимствованного кода — в [NOTICE.md](NOTICE.md).
