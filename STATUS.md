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
- Задокументировано, **не реализовано**: граница «снимок + эффекты», протокол [race-presentation/1](docs/contracts/PRESENTATION.md) и JSON Schema, Flutter-просмотрщик как отдельный хост. `tools/check_structure.py` проверяет будущие цели презентации и валидность схем.
- Следующий шаг презентации — этап V1 в [Roadmap](docs/experiment/ROADMAP.md).

## Do next
1. Подтвердить/уточнить P0 контракт (размеры, стартовый grid, шкалы, ID, error semantics).
2. Принять ADR по модели времени и представлению progress/lateral; уточнить numeric profile.
3. P1: написать failing scenario tests, добавить RaceSession и действительный headless заезд с scripted intents.
4. Добавить файловый adapter, без включения JSON-парсера в core.
5. Отметить результаты в этом документе, не выдавать проект документации за реализацию.

Прогресс отмечается после фактического тестирования. Не объявлять будущие этапы завершёнными на основании наличия интерфейса.
