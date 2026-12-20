# Состояние проекта

**Дата baseline:** 2026-12-20. **Активный этап:** P0.
**Отличать:** принятое направление / рабочий проект контракта / реализованная возможность.

## Реализовано в стартовом наборе
- публичные C++ DTO минимального профиля P0: идентификаторы, track sections, characters, crews, Stamina, состояния компонентов, ограничения времени;
- чистый валидатор input с понятными ошибками и отсутствием DB/UE/IO;
- демонстрационный typed fixture и CLI `validate-demo`;
- тесты валидатора (включая категории 1/2/4, ошибки состава, диапазонов, геометрии baseline и идентичности);
- автономная CMake-конфигурация и CI workflow; локальный fallback smoke;
- документированные будущие контракты, источники, цели, ограничения и roadmap.

## Не реализовано
- RaceSession, движение, решение действий, RNG, time stepping, finish, collision, injury, JSON5 parsing, события, telemetry, checkpoint, replay, Workbench;
- контракт полного набора психологии, effects, goals, RacePlan и action catalog;
- внешние адаптеры мира, DuckDB/Lua/UE;
- числовой баланс и кроссплатформенный детерминизм;
- проверка применимости архитектуры к глобальной стратегии.

## Verification evidence
See [baseline report](docs/experiment/BASELINE_REPORT.md). Direct native smoke: 38 checks, zero failures; structure guard passed. CMake config and multiplatform CI not executed locally.

## Presentation (ADR-0005/0006)
- Задокументировано: граница «снимок + эффекты», протокол [race-presentation/1](docs/contracts/PRESENTATION.md) и JSON Schema, Flutter-просмотрщик как отдельный хост.
- Реализовано (V1): цель `race_presentation` (типы кадров, `IRacePresenter`, `NullPresenter`, `makeBegin`, проверки), адаптер `race_present_jsonl`, `race-cli present-demo`, заранее написанный демо-поток `fixtures/presentation/scripted_demo.jsonl` (не симуляция). `tools/check_structure.py` проверяет зависимости целей презентации и валидность схем.
- Проверено локально: CMake-сборка (GCC), 6 тестов CTest, `tools/smoke.py` с `-Werror` на GCC и Clang, сборка только ядра с `-DRACE_BUILD_PRESENTATION=OFF`, все кадры golden-файла по JSON Schema. Windows/macOS CI не запускались.
- Реализовано (V2): пакеты Dart в `viewer/packages/`: `race_presentation_protocol` (кадры, декодер строк, читатель с правилами контракта), `race_prepared_frame` (готовые операции рисования, вход отрисовщика), `race_vector_prepare` (схематичная раскладка трассы, токены, каталог SVG-глифов, подготовка кадра, интерполяция для показа). Проверено локально на Dart 3.14: `dart analyze` без замечаний, 39 тестов, включая чтение того же golden-файла, что пишет C++.
- Реализовано (V3): стиль «Арена» в `viewer/design` — 32 символа, светлая и тёмная таблицы токенов, проверка контраста; токены попадают в Dart генератором `viewer/tool/gen_arena_tokens.py`.
- Реализовано (V4): `viewer/apps/race_viewer` — отрисовщик над `PreparedFrame`, камера из wspinger, плеер (play/pause/step, ползунок, скорость), открытие `.jsonl`, светлая и тёмная тема. Проверено локально: `dart analyze` без замечаний; 45 тестов пакетов и 18 тестов приложения, включая 9 golden-картинок; `flutter build linux --release` собирается, приложение запускается и играет демо (Xvfb). Задача CI `viewer` добавлена, но ещё не запускалась; golden-картинки сделаны в этом окружении и на другой машине могут отличаться в пикселях.
- Не реализовано: живой режим (чтение stdout `race-cli`), настоящие снимки из RaceSession, Windows и macOS сборки.
- Реализовано (V5, живой режим): `race-cli present-demo --pace N` выдаёт кадры в темпе заезда (N — во сколько раз быстрее реального времени); просмотрщик читает растущий поток: `race_viewer --run race-cli present-demo --pace 1` запускает CLI сам, `race-cli … | race_viewer --stdin` читает стандартный ввод. Воспроизведение идёт на 1 секунду позади последнего снимка, кнопка «к эфиру» возвращает к краю. Если просмотрщик закрыт раньше конца, CLI пишет `write_failed` в stderr и завершается с кодом 0. Проверено локально: CTest 9/9, 49 тестов пакетов и 21 тест приложения, живой запуск обоими способами под Xvfb. Снимки пока идут из сценария, а не из RaceSession: эта часть V5 ждёт P1.
- Следующий шаг презентации — этап V6 в [Roadmap](docs/experiment/ROADMAP.md) (после P1/P2) или камера, следящая за экипажами.

## Do next
1. Подтвердить/уточнить P0 контракт (размеры, стартовый grid, шкалы, ID, error semantics).
2. Принять ADR по модели времени и представлению progress/lateral; уточнить numeric profile.
3. P1: написать failing scenario tests, добавить RaceSession и действительный headless заезд с scripted intents.
4. Добавить файловый adapter, без включения JSON-парсера в core.
5. Отметить результаты в этом документе, не выдавать проект документации за реализацию.

Прогресс отмечается после фактического тестирования. Не объявлять будущие этапы завершёнными на основании наличия интерфейса.
