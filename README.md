# Chariot Race Simulation

Автономный исследовательский проект для игры «Школа колесниц» и будущего общего simulation-framework. Версия стартового репозитория 0.1.0, 20.12.2026.

**Цель:** реализовать полный заезд колесниц как независимую вложенную симуляцию, а не разработать всю школу или весь framework. Проверить на реальном игровом примере, как выделять механики, владеть данными, обмениваться результатами и тестировать интеграции.

**Текущий статус:** P6 (локально). Заезд по дорожкам с перестроениями, контактами, авариями, характеристиками и снаряжением, решениями возниц и лошадей по каталогу действий, командами игрока и сигналами владельца, агрессией, поломками и травмами; повтор по журналу, контрольные точки и продолжение, серии заездов, тестовый мир. Правила решений и формулы — простые заглушки до этапа настройки (P2D). Подробно — [STATUS.md](STATUS.md).

## Карта документов

| Задача | Читать |
|---|---|
| Начать работу в репозитории | [AGENTS.md](AGENTS.md), [CONTRIBUTING.md](CONTRIBUTING.md), [STATUS.md](STATUS.md) |
| Понять игру и мир, включая механики вне заезда | [World overview](docs/world/WORLD_OVERVIEW.md), [World systems](docs/world/WORLD_SYSTEMS.md) |
| Понять целевую архитектуру будущих игр | [Target architecture](docs/architecture/TARGET_ARCHITECTURE.md) |
| Понять разделение текущего модуля | [Module boundaries](docs/architecture/MODULE_BOUNDARIES.md), [Dependency rules](docs/architecture/DEPENDENCIES.md) |
| Понять текущий эксперимент | [Experiment charter](docs/experiment/CHARTER.md), [Roadmap](docs/experiment/ROADMAP.md), [Verification](docs/experiment/VERIFICATION.md) |
| Спроектировать заезд | [Race design](docs/experiment/RACE_DESIGN.md), [Time and determinism](docs/experiment/TIME_AND_DETERMINISM.md) |
| Работать с API и интеграциями | [Contracts](docs/contracts/RACE_API.md), [World integration](docs/contracts/WORLD_INTEGRATION.md), [Content](docs/contracts/CONTENT.md), [Game session](docs/contracts/SESSION.md) |
| Визуализация заезда | [Viewer](viewer/README.md), [Presentation contract](docs/contracts/PRESENTATION.md), [ADR-0005](docs/architecture/adr/0005-presentation-boundary.md), [ADR-0006](docs/architecture/adr/0006-flutter-viewer-host.md) |
| Политика принятия решений | [ADR index](docs/architecture/adr/README.md) |
| Прочитать полные исходные обсуждения | [Reference archive](docs/reference/README.md) |

Рабочие документы — сжатые и уточняемые спецификации этого проекта. Архив источников фиксирует исходный дизайн и исходное предложение, но не автоматически утверждает все формулы или future API. При конфликте следовать правилам приоритета в AGENTS.md, фиксировать вопрос в ADR.

## Сборка

Требуется компилятор C++20 (GCC/Clang/MSVC) и CMake >= 3.20. В стартовом варианте внешние библиотеки не нужны.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build
ctest --test-dir build --output-on-failure
./build/race-cli --help
./build/race-cli validate-demo
./build/race-cli run fixtures/lanes/oval_v2.json --rules fixtures/rules/baseline.json \
    --script fixtures/lanes/oval_script.json --events events.jsonl
./build/race-cli present fixtures/lanes/oval_v5.json --policy utility --scope debug --out race.jsonl
./build/race-cli present-demo --out demo.jsonl
./build/race-cli present-demo --pace 1     # в темпе заезда, для живого просмотра
```

`present` прогоняет настоящий заезд и пишет его как поток визуализации [race-presentation/1](docs/contracts/PRESENTATION.md) (`--scope debug` добавляет скрытые значения, `--every N` — снимок раз в N тиков); `present-demo` пишет тот же формат по заранее написанному сценарию (это не симуляция заезда). У обеих команд с `--pace N` кадры выходят в темпе заезда, ускоренного в N раз; так их читает [просмотрщик](viewer/README.md) в живом режиме.

`serve <состав>` — игровой хост для окна игры ([race-session/1](docs/contracts/SESSION.md)): один процесс на всю игру, команды окна (`start`, `step`, `action`, `signal`, `quit`) по строкам stdin, ответы сессии и кадры каждого заезда в stdout; шаг идёт по тикам и останавливается на решении игрока.

Для multi-config генераторов (например Visual Studio) добавить `--config Debug` к build, `-C Debug` к ctest. Путь бинарника обычно `build/Debug/race-cli.exe`.

Проверка библиотеки без CLI и тестов:

```sh
cmake -S . -B build-core -DRACE_BUILD_CLI=OFF -DRACE_BUILD_PRESENTATION=OFF -DBUILD_TESTING=OFF -DRACE_BUILD_JSON=OFF
cmake --build build-core
```

Если CMake отсутствует, временная проверка GCC/Clang на Linux: `python3 tools/smoke.py`. Она компилирует те же исходники и тесты, но **не заменяет** проверку CMake в CI.

В `fixtures/` лежат JSON-входы schema 1 и 2, базовый ruleset и сценарий темпа; у каждого есть типизированный C++ двойник. Файлы читает адаптер `adapters/race_json` (nlohmann/json 3.11.3 в `third_party/`, MIT); ядро JSON не видит.

## Проверка границ

`module_manifest.json` — первый машиночитаемый descriptor: текущие и запланированные операции, владение, allowed imports и пути к контрактам. Это не runtime registry платформы. `python3 tools/check_structure.py` (Python >= 3.9) проверяет объявленные прямые include ядра и ссылки рабочих документов; CI дополняет её отдельной сборкой. Это ограниченная статическая проверка, не анализ произвольных C++ зависимостей/side effects.

## Инициализация Git

Распаковать архив, войти в каталог проекта:

```sh
git init -b main
git add .
git commit -m "Initialize standalone chariot race simulation prototype"
```

Создание удалённого репозитория, публикация и выбор лицензии остаются владельцу проекта. Не предполагается автоматически открытая лицензия. GV2 (ue5test) не меняется.

## Принцип развития

Сначала доказать независимость, контракты и один воспроизводимый заезд; затем пространственные взаимодействия, текущее состояние, автономию, последствия и интеграции. Выносить в общий framework только проверенные и действительно повторно используемые механизмы.
