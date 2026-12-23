# Presentation contract: race-presentation/1 (draft v1)

## Status and scope
Контракт сменяемой границы визуализации по [ADR-0005](../architecture/adr/0005-presentation-boundary.md). Потребитель первого бэкенда — Flutter-просмотрщик ([ADR-0006](../architecture/adr/0006-flutter-viewer-host.md)). Машиночитаемая схема кадров — [race_presentation_v1.schema.json](schemas/race_presentation_v1.schema.json).

Реализовано (этап V1): C++-цель `race_presentation` (типы кадров, `IRacePresenter`, `NullPresenter`, `makeBegin`, проверки кадров) и адаптер `race_present_jsonl` (писатель потока), команда `race-cli present-demo`. Демо-поток `fixtures/presentation/scripted_demo.jsonl` — заранее написанный сценарий, а не симуляция. Читатель потока реализован в Dart-пакете `viewer/packages/race_presentation_protocol` (этап V2): декодер строк, разбор кадров и правила таблицы ниже. Читателя на C++ нет.

Этап V6: `SessionProjection` (`include/chariot/presentation/session_projection.hpp`) строит кадры из настоящего `RaceSession` — `RaceView` и `RaceEvent` — по модели дорожек [ADR-0007](../architecture/adr/0007-lane-model.md); `race-cli present <input.json> …` прогоняет заезд по тику и пишет поток (`--scope debug` добавляет скрытые значения, `--every N` — снимок раз в N тиков, `--pace` — темп). Показ не меняет заезд: проверено тестом (тот же digest, что без показа). Пример — [oval_race.jsonl](../../fixtures/presentation/oval_race.jsonl).

Темп выдачи кадров — забота хоста, а не протокола: `race-cli present-demo --pace N` пишет те же байты, что и без `--pace`, только с паузами между снимками (этап V5). Читатель не должен опираться на время прихода строк; время кадра — это его `tick`.

Протокол переносит производные данные для показа. Он не является сохранением, replay-журналом, telemetry или DecisionTrace и не участвует в результате заезда.

## C++ interface
Объявлен в [presentation.hpp](../../include/chariot/presentation/presentation.hpp):
```cpp
namespace chariot::presentation {
class IRacePresenter {
public:
    virtual ~IRacePresenter() = default;
    virtual void begin(const PresentationBegin&) = 0;
    virtual void present(const PresentationSnapshot&) = 0;
    virtual void effect(const PresentationEffect&) = 0;
    virtual void end(const PresentationEnd&) = 0;
};
}
```
- Методы ничего не возвращают в заезд. Ошибка презентера (например запись в закрытый поток) не меняет заезд; хост может остановить показ и продолжить или прервать заезд по своим правилам, но не выдаёт это за спортивный исход.
- Порядок вызовов: ровно один `begin`, затем любые `present` и `effect`, затем ровно один `end`.
- Публичные заголовки: `include/chariot/presentation/`, адаптер — `adapters/presentation_jsonl/include/chariot/presentation_jsonl/`. Ядро их не включает.

### JSONL writer
[`JsonlPresenter`](../../adapters/presentation_jsonl/include/chariot/presentation_jsonl/jsonl_presenter.hpp) строже читателя: проверяет каждый кадр функциями `validateBegin/validateSnapshot/validateEffect`, а повтор или уменьшение `revision`/`sequence` и нарушение порядка кадров считает ошибкой хоста. При первой ошибке он прекращает запись и хранит её в `error()`; заезду он ничего не сообщает. Дробные числа округляются до 0,001 от точного двоичного значения (как `printf("%.3f")`), разделитель — всегда точка, независимо от локали процесса; снимок с тиком меньше прежнего — ошибка хоста; каждая строка завершается `\n` и сбрасывается в поток.

## Transport
- Кадр — один объект JSON в одной строке UTF-8 (JSON Lines). Писатель завершает строку `\n`; читатель принимает и `\r\n`, пропускает BOM UTF-8 в начале и читает последний целый кадр без `\n`. Файл и живой поток читаются одинаково.
- Пустые строки (и строки из одних пробелов) пропускаются. После `end` любая другая строка — ошибка `invalid_order`. Последняя строка без `\n`, которая не разбирается как JSON, считается обрезанной закрытием источника: поток помечается `truncated`, а не ошибкой.
- Поле, присланное как `null`, — ошибка `invalid_frame`, как и в JSON Schema; целое число можно записать как `5.0`.
- JSON Schema проверяет форму одного кадра. Правила, связывающие поля или кадры (`startLane` меньше `laneCount` первой секции, `lap` не больше `laps`, порядок кадров, рост ревизий, неубывающий `tick`, экипажи снимка совпадают с `begin`), проверяют только писатель и читатель.
- Предел длины одного кадра — 1 МиБ без перевода строки. Длиннее — ошибка `frame_too_large`, кадр не накапливается в памяти.
- Источник — файл `.jsonl` или stdout хоста. Диагностика хоста идёт только в stderr, stdout содержит только кадры. Исключение — игровой хост `race-cli serve` ([race-session/1](SESSION.md)): там между кадрами идут строки сессии (`kind` начинается с `session.`), а у каждого заезда свой поток кадров от `begin` до `end`.
- Целые числа (`revision`, `tick`, `sequence`, `tickDurationUs`) — неотрицательные и не больше 2^53 − 1. Дробные — конечные. Единицы: метры, метры в секунду, микросекунды, логические тики.
- ID — непустые строки, регистр важен; индекс массива ID не является.

## Frames
Каждый кадр имеет поле `kind`.

### begin
Первый кадр потока, ровно один.
```json
{"kind":"begin","protocol":"race-presentation","schemaVersion":1,"raceId":"race.demo","scope":"public","tickDurationUs":100000,"track":{"trackId":"track.demo_oval","laps":2,"sections":[{"sectionId":"s1","kind":"straight","lengthMeters":180,"laneCount":4},{"sectionId":"s2","kind":"turn","lengthMeters":90,"laneCount":4}]},"crews":[{"crewId":"crew.a","driverId":"driver.a","horseIds":["horse.a1"],"startLane":0,"controlMode":"automatic"}]}
```
- `track` повторяет понятия `TrackDefinition` из входа: порядок секций — порядок прохождения, круг замыкается после последней секции. `lengthMeters` — длина по дорожке 0 (самой внутренней).
- Необязательные поля модели дорожек (V6): `track.laneCount` — дорожек на трассе (секция открывает не больше); у поворота `innerRadiusMeters` (радиус дорожки 0) и `laneSpacingMeters` (шаг между средними линиями дорожек). Это геометрия для рисования и длины дорожек, а не ширина для столкновений. `lateralMeters` считается по шагу первого поворота, у которого он задан (иначе 1,5 м): при разном шаге у поворотов дорожки рисуются по этому одному шагу.
- С G1 (ADR-0018) секция в `track.sections` может нести необязательные `roughness` (0..1, неровный участок) и `obstacles` (неподвижные препятствия: `obstacleId`, `atFraction` — доля длины секции, одинаковая на всех дорожках, `lanes` — открытые дорожки секции без повторов). `roughness` 0 значит то же, что отсутствие поля. Проверки показа не сверяют эти поля с видом секции (это делает проверка входа заезда). Просмотрщик штрихует неровный участок тем гуще, чем он неровнее, и рисует каждое препятствие на его дорожках в его точке секции.
- `crews` упорядочены по `crewId`, сравнение — по байтам UTF-8. Число лошадей задаёт категорию (1/2/4); ID лошадей в экипаже не повторяются. `startLane` считается с 0 и меньше числа дорожек трассы (`track.laneCount`, без него — `laneCount` первой секции).
- `scope`: `public` (по умолчанию), `player` или `debug`. В `public` поле `debug` в снимках отсутствует; в `player` (с G4, ADR-0021) оно есть только у экипажей, которыми правит игрок (`controlMode` `player_driver`), — игровое окно показывает свою колесницу и не видит скрытых значений соперников; в `debug` — у всех.

### snapshot
Durable состояние на конец логического тика. Хост может публиковать снимок не на каждом тике; ревизия при этом всё равно строго растёт.
```json
{"kind":"snapshot","revision":12,"tick":12,"status":"running","crews":[{"crewId":"crew.a","lap":1,"sectionId":"s1","progressMeters":13.2,"lateralMeters":1.4,"speedMps":11.0,"state":"racing","badges":[]}]}
```
- `revision` строго растёт. Снимок с той же или меньшей ревизией читатель **отбрасывает** без ошибки.
- `tick` — логический тик ядра; у снимков он не убывает (два снимка могут прийти на одном тике с разными ревизиями). Снимок с тиком меньше прежнего — ошибка `invalid_order`. `status` — состояние сессии: `ready`, `running`, `waiting_for_input`, `completed`, `faulted`, `aborted`.
- В `crews` есть каждый экипаж из `begin`, по одному разу, в порядке `crewId`.
- `lap` начинается с 1 и не больше `track.laps` (у финишировавшего экипажа он равен `laps`). `sectionId` — текущая секция. `progressMeters` — пройденное вдоль дорожки 0 расстояние от линии старта с учётом кругов; на стартовой решётке позади линии оно отрицательное, а `lap` равен 1.
- `lateralMeters` — знаковое смещение от эталонной линии, положительное наружу. Эталонная линия — средняя линия дорожки 0 ([ADR-0007](../architecture/adr/0007-lane-model.md)): дорожка i лежит на `i × шаг`, во время перестроения смещение идёт между дорожками, а экипаж, потерявший управление, рисуется посередине между своей дорожкой и той, куда его сносит (ядро не даёт доли заноса). Только для рисования; ядро ширину не считает.
- Необязательные `lane`, `targetLane`, `laneChange` (V6): дорожка, в которой экипаж (при перестроении — та, из которой он уходит), дорожка, в которую он перестраивается, и доля пройденного перестроения 0..1. `targetLane` требует `lane`, `laneChange` требует `targetLane`; обе дорожки меньше `track.laneCount`.
- `state`: `racing`, `finished`, `dnf`, `withdrawn`, `incapacitated`. Необязательное `place` — место в классификации, только когда оно официально.
- `badges` — семантические метки для значков: `injury`, `refused`, `contact`, `exhausted`, `component_damage`. Неизвестную метку бэкенд показывает нейтрально или пропускает. `race-cli present` ставит `contact` и `refused` на 1 секунду заездного времени после события и хотя бы на один снимок, даже если снимки реже (`--every`), `injury` — если у кого-то в экипаже есть травма, `exhausted` — когда силы ведущего кончились, `component_damage` — когда состояние рамы, хода или упряжи ниже 0,5 (`SessionProjection::component_damage_below`).
- Необязательное `debug` — объект со скрытыми значениями (число, строка или `true/false`), при `scope = "debug"` у всех экипажей, при `scope = "player"` — только у экипажей игрока; обычный показ его не использует (игровое окно показывает его в панели своей колесницы). Ключи от `race-cli present`: `sectionFraction`, `blocked`, `controlLost`, `wreck`, `panic`, `driftLane`, `topSpeedMps`, `accelerationMps2`, `handling`, `coordination`, `controlFocus`, `action`, `signal`, `driverExhausted`, `riderless`, состояния снаряжения `frameCondition`/`runningGearCondition`/`harnessCondition`, у ведущего и лошадей `driver.stamina`, `horseN.stamina` (доля от максимума), `.fear`, `.willToWin`. Набор не закреплён и растёт.
- Снимка достаточно для полной перерисовки: бэкенд не должен восстанавливать состояние из эффектов.

### effect
Разовое событие для показа.
```json
{"kind":"effect","sequence":3,"effectId":"contact","tick":12,"subjects":["crew.a","crew.b"],"sectionId":"s1"}
```
- `sequence` строго растёт. Эффект с той же или меньшей `sequence` отбрасывается.
- `effectId` — семантический ID: `started`, `section_entered`, `pass_completed`, `contact`, `horse_refused`, `injury_sustained`, `component_failure`, `crew_withdrawn`, `finish_crossed`, `completed`; с V6 ещё `lane_change_started`, `lane_change_completed`, `lane_change_failed`, `control_lost`, `control_regained`, `crew_wrecked`, `aggression`, `dodged`, `crew_riderless`, `crew_left_track`, с G1 (ADR-0018) ещё `obstacle_cleared` (у `aggression`, `dodged` и `contact` второй участник — второй субъект; у столкновения с неподвижным препятствием субъект один). `pass_completed` из настоящего заезда выводится из порядка экипажей между снимками: у ядра такого события нет. Набор растёт вместе с событиями ядра (RACE_API.md, Events); неизвестный ID бэкенд пропускает. `tick` эффекта — тик, в котором случилось событие ядра. Эффекты пишутся перед снимком, который показывает их последствия: тик эффекта не больше тика следующего снимка и может быть больше тика предыдущего. Просмотрщик показывает эффект, когда воспроизведение доходит до его тика. С `--pace` CLI пишет эффекты сразу, а паузу выдерживает перед снимком, поэтому эффект приходит раньше своего снимка на один шаг темпа; на показ это не влияет. У выведенного `pass_completed` это тик снимка, в котором сменился лидер пары (с запасом 2 м, `SessionProjection::pass_margin_m`). Просмотрщик рисует эффекты без своего символа (`obstacle_cleared`, `control_lost`, `crew_wrecked`, `crew_riderless`, `crew_left_track`, `aggression`, `lane_change_failed`, `dodged`, `control_regained`) кольцом вокруг экипажа. Порядок `subjects` значим, где событие его задаёт: у `pass_completed` сначала обгоняющий, потом обогнанный; у `contact` и `completed` порядок не важен.
- `subjects` — ID экипажей; эффект с неизвестным экипажем отбрасывается. Необязательное `sectionId`.
- Эффект можно потерять без вреда. Он не повторяется после перемотки или перезапуска показа.

### end
Последний кадр, ровно один.
```json
{"kind":"end","reason":"completed"}
```
`reason`: `completed`, `faulted`, `aborted`, `stopped` (хост прекратил показ, заезд мог продолжиться).

## Reader rules and errors
| Ситуация | Поведение |
|---|---|
| Строка не JSON или не объект | Ошибка `malformed_frame`, поток прекращается |
| Первый кадр не `begin` | Ошибка `missing_begin` |
| `protocol` не `race-presentation` или `schemaVersion` не 1 | Ошибка `unsupported_version` |
| Неизвестный `kind` | Ошибка `unknown_frame_kind` |
| Нет обязательного поля или неверный тип | Ошибка `invalid_frame` с путём поля |
| Неизвестное необязательное поле | Игнорируется |
| Старая ревизия снимка или `sequence` эффекта | Кадр отбрасывается, ошибки нет |
| Кадр после `end` или второй `begin` | Ошибка `invalid_order` |
| Снимок с тиком меньше прежнего | Ошибка `invalid_order` |
| Поток оборвался без `end` (в том числе файл, обрезанный после целой строки или посреди последней) | Показ останавливается на последнем снимке, отметка `truncated` |

Ошибки — типизированные коды, без молчаливой подмены значений.

## Versioning
`schemaVersion` независим от `input_schema_version`, версии ruleset и будущих версий outcome/checkpoint. Пока v1 — черновик (ни один поток не опубликован вне репозитория), одно уточнение смысла сделано без новой версии: `lateralMeters` был помечен предварительным, и в V6 эталонной линией стала средняя линия дорожки 0 вместо её внутреннего края (ADR-0007); потоки V1–V5 рисуются на полдорожки ближе к внутренней бровке. Дальнейшие такие изменения — уже новой версией. Добавление необязательного поля или нового значения `effectId`/`badges` не меняет версию. Удаление, переименование, смена смысла или единиц поля — новая версия и ADR.

## Verification
- Сделано (V1): `tests/presentation_test.cpp` — `makeBegin`, проверки кадров, раскладка строк, экранирование, ошибки порядка и устаревших ревизий у писателя, воспроизводимость демо; CTest `cli-present-demo-golden` сравнивает вывод `race-cli present-demo` с [golden-файлом](../../fixtures/presentation/scripted_demo.jsonl). Все кадры golden-файла проходят JSON Schema (проверено `jsonschema` локально, в CI пока не запускается).
- Сделано (V2): тот же golden-файл читается пакетом `race_presentation_protocol` (110 снимков, 5 эффектов, конец `completed`); каждое правило таблицы читателя покрыто тестом в `viewer/packages/race_presentation_protocol/test/`. `race_vector_prepare` готовит из каждого снимка демо кадр с конечной геометрией внутри границ.
- Сделано (V4): приложение `race_viewer` показывает тот же поток; golden-картинки кадров в `viewer/apps/race_viewer/test/goldens/`.
- Сделано (V5): `LiveRecording` читает поток по кускам и даёт те же кадры, что чтение файла целиком (`viewer/packages/race_presentation_protocol/test/live_test.dart`). CTest `cli-present-demo-paced-golden` проверяет, что `--pace` не меняет содержимое потока, `cli-present-demo-bad-pace` — отказ на неверное значение, `cli-present-demo-closed-reader` (не Windows) — что закрытый читатель даёт `write_failed` и код 0.
- Сделано (V6): `tests/projection_test.cpp` — заезд, показанный по тику через `SessionProjection` и писатель, даёт тот же digest и число тиков, что без показа; каждый кадр настоящего заезда проходит проверки писателя; есть геометрия поворотов, отрицательный прогресс на решётке, перестроения, отладочные значения только в `debug`. CTest `cli-present-race-golden` (Linux: заезд воспроизводим только в одном профиле сборки, ADR-0009) сравнивает `race-cli present` с [oval_race.jsonl](../../fixtures/presentation/oval_race.jsonl); файл проходит JSON Schema и читается Dart-пакетом.
