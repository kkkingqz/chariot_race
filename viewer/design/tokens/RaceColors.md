---
title: Race Colors (Arena)
status: draft
version: 0.1
updated: 2026-12-20
---

# Цвета «Арены»

> **Источник значений:** таблицы ниже. Скрипт [`build_previews.py`](../tools/build_previews.py) берёт цвета прямо отсюда, проверяет контраст и строит превью.
> **Основа:** структура и нейтральные цвета из `design/tokens/StateColors.md` wspinger (холст, подписи, красный/янтарный/зелёный значков). Песок, камень, лошади и цвета партий добавлены для «Арены».
> **Стиль выбран владельцем 2026-12-20:** вариант C «Арена».

## Принципы

1. **Цвет экипажа — партия.** Четыре партии цирка: красные, синие, зелёные, белые. Это не состояние: красный здесь не значит «упало».
2. **Выбывший экипаж серый.** Сошёл, снят или выбыл — `crew.out.*`, причина в значке.
3. **Причина и событие — значок и эффект.** Значок держится, пока метка есть в снимке; эффект короткий и может потеряться.
4. **Тёмная тема — те же роли.** Меняется только таблица значений.

## Роли в глифах

Каждый `<path>` в SVG несёт `data-role`. Цвет берётся так:

| `data-role` | Токен |
|---|---|
| `body`, `edge` | `crew.<партия>.body`, `crew.<партия>.edge` (у возничего и колесницы) |
| `badgeGlyph` | `badge.glyph` |
| `fxWarning`, `fxDanger`, `fxPositive`, `fxNeutral`, `fxGlyph` | `fx.warning`, `fx.danger`, `fx.positive`, `fx.neutral`, `fx.glyph` |
| любая другая `<role>` | `glyph.<role>` |

## Светлая тема

| Токен | Значение | Назначение |
|---|---|---|
| `arena.canvas` | `#FFFFFF` | Фон за пределами арены |
| `arena.sand` | `#EFE6D2` | Дорожка |
| `arena.sand.line` | `#C9B99A` | Пунктир между полосами, рамка участков |
| `arena.sand.hatch` | `#C9B99A` | Закрытые дорожки сужения |
| `section.straight` | `#EFE6D2` | Участок «прямая» (= arena.sand) |
| `section.turn` | `#D2E2F2` | Участок «поворот» |
| `section.rough` | `#E0C690` | Участок «неровно» |
| `section.rough.hatch` | `#A8865A` | Штриховка неровного участка |
| `section.obstacle` | `#EDAA9C` | Участок с препятствием |
| `section.narrow` | `#BDB3DA` | Участок «сужение» |
| `arena.infield` | `#E4EDE0` | Поле внутри дорожки |
| `arena.wall` | `#8C857A` | Внешний борт |
| `arena.kerb` | `#8C857A` | Внутренний бортик |
| `arena.label` | `#202124` | Подписи |
| `arena.label.secondary` | `#5F6368` | Вторичные подписи |
| `arena.label.plate` | `#FFFFFF` | Подложка подписи |
| `glyph.stone` | `#D5D0C6` | Спина, основание меты, счётчик кругов |
| `glyph.stoneEdge` | `#8C857A` | Контур камня |
| `glyph.meta` | `#B07D14` | Конусы меты, яйца счётчика, венок |
| `glyph.metaEdge` | `#7A5410` | Контур меты |
| `glyph.horse` | `#8D6E4F` | Лошадь |
| `glyph.horseEdge` | `#5E4630` | Контур лошади, грива, хвост |
| `glyph.rein` | `#5E4630` | Вожжи |
| `glyph.wheel` | `#3C4043` | Колёса и ось |
| `glyph.wood` | `#7A5A3A` | Дышло, ярмо, древко, кнут, опоры |
| `glyph.skin` | `#E8C4A0` | Лицо возничего |
| `glyph.obstacle` | `#B06000` | Препятствие |
| `glyph.obstacleEdge` | `#7A4100` | Контур препятствия |
| `glyph.obstacleMark` | `#FFFFFF` | Полосы на препятствии |
| `glyph.sand` | `#EFE6D2` | Песок в значках участков (= arena.sand) |
| `glyph.sandLine` | `#C9B99A` | = arena.sand.line |
| `glyph.sandHatch` | `#B3A07C` | Штриховка в значке участка |
| `glyph.startLight` | `#FFFFFF` | Светлые клетки |
| `glyph.startDark` | `#202124` | Тёмные клетки |
| `glyph.cloth` | `#FFFFFF` | Мáппа |
| `glyph.clothEdge` | `#80868B` | Складки мáппы |
| `crew.red.body` | `#D93025` | Красные |
| `crew.red.edge` | `#8C1A12` |  |
| `crew.blue.body` | `#1A73E8` | Синие |
| `crew.blue.edge` | `#0D47A1` |  |
| `crew.green.body` | `#1E8E3E` | Зелёные |
| `crew.green.edge` | `#0D5223` |  |
| `crew.white.body` | `#FFFFFF` | Белые |
| `crew.white.edge` | `#3C4043` |  |
| `crew.out.body` | `#9AA0A6` | Не в гонке: сошёл, снят, выбыл |
| `crew.out.edge` | `#5F6368` |  |
| `badge.halo` | `#EFE6D2` | Ореол значка (= arena.sand) |
| `badge.glyph` | `#FFFFFF` | Символ на значке |
| `badge.injury` | `#C5221F` |  |
| `badge.incapacitated` | `#C5221F` |  |
| `badge.component_damage` | `#C5221F` |  |
| `badge.contact` | `#B06000` |  |
| `badge.refused` | `#B06000` |  |
| `badge.exhausted` | `#5F6368` |  |
| `badge.dnf` | `#5F6368` |  |
| `badge.withdrawn` | `#5F6368` |  |
| `badge.finished` | `#137333` |  |
| `fx.warning` | `#B06000` | Контакт, отказ лошади |
| `fx.danger` | `#C5221F` | Травма, поломка |
| `fx.positive` | `#137333` | Обгон, финиш |
| `fx.neutral` | `#3C4043` | Новый участок, снят с заезда |
| `fx.glyph` | `#FFFFFF` | Символ внутри эффекта |

## Тёмная тема

| Токен | Значение | Назначение |
|---|---|---|
| `arena.canvas` | `#1B1D22` | Фон за пределами арены |
| `arena.sand` | `#3A3427` | Дорожка |
| `arena.sand.line` | `#6B604A` | Пунктир между полосами, рамка участков |
| `arena.sand.hatch` | `#6B604A` | Закрытые дорожки сужения |
| `section.straight` | `#3A3427` | Участок «прямая» (= arena.sand) |
| `section.turn` | `#2A4A66` | Участок «поворот» |
| `section.rough` | `#5A4426` | Участок «неровно» |
| `section.rough.hatch` | `#8E7046` | Штриховка неровного участка |
| `section.obstacle` | `#2A100E` | Участок с препятствием |
| `section.narrow` | `#6E6090` | Участок «сужение» |
| `arena.infield` | `#1F2A22` | Поле внутри дорожки |
| `arena.wall` | `#8C857A` | Внешний борт |
| `arena.kerb` | `#8C857A` | Внутренний бортик |
| `arena.label` | `#E8EAED` | Подписи |
| `arena.label.secondary` | `#9AA0A6` | Вторичные подписи |
| `arena.label.plate` | `#1B1D22` | Подложка подписи |
| `glyph.stone` | `#4A4640` | Спина, основание меты, счётчик кругов |
| `glyph.stoneEdge` | `#8C857A` | Контур камня |
| `glyph.meta` | `#E0B04F` | Конусы меты, яйца счётчика, венок |
| `glyph.metaEdge` | `#8A6420` | Контур меты |
| `glyph.horse` | `#A88664` | Лошадь |
| `glyph.horseEdge` | `#5E4630` | Контур лошади, грива, хвост |
| `glyph.rein` | `#8C7258` | Вожжи |
| `glyph.wheel` | `#C4C8CF` | Колёса и ось |
| `glyph.wood` | `#B08A60` | Дышло, ярмо, древко, кнут, опоры |
| `glyph.skin` | `#D9B48E` | Лицо возничего |
| `glyph.obstacle` | `#F0B44C` | Препятствие |
| `glyph.obstacleEdge` | `#A06A10` | Контур препятствия |
| `glyph.obstacleMark` | `#1B1D22` | Полосы на препятствии |
| `glyph.sand` | `#3A3427` | Песок в значках участков (= arena.sand) |
| `glyph.sandLine` | `#6B604A` | = arena.sand.line |
| `glyph.sandHatch` | `#7D7058` | Штриховка в значке участка |
| `glyph.startLight` | `#E8EAED` | Светлые клетки |
| `glyph.startDark` | `#202124` | Тёмные клетки |
| `glyph.cloth` | `#E8EAED` | Мáппа |
| `glyph.clothEdge` | `#9AA0A6` | Складки мáппы |
| `crew.red.body` | `#E8655A` | Красные |
| `crew.red.edge` | `#FAD2CF` |  |
| `crew.blue.body` | `#5E97F6` | Синие |
| `crew.blue.edge` | `#D2E3FC` |  |
| `crew.green.body` | `#4CB86A` | Зелёные |
| `crew.green.edge` | `#CEEAD6` |  |
| `crew.white.body` | `#E8EAED` | Белые |
| `crew.white.edge` | `#9AA0A6` |  |
| `crew.out.body` | `#6B7079` | Не в гонке: сошёл, снят, выбыл |
| `crew.out.edge` | `#C4C8CF` |  |
| `badge.halo` | `#3A3427` | Ореол значка (= arena.sand) |
| `badge.glyph` | `#1B1D22` | Символ на значке |
| `badge.injury` | `#F28B82` |  |
| `badge.incapacitated` | `#F28B82` |  |
| `badge.component_damage` | `#F28B82` |  |
| `badge.contact` | `#F0B44C` |  |
| `badge.refused` | `#F0B44C` |  |
| `badge.exhausted` | `#C4C8CF` |  |
| `badge.dnf` | `#C4C8CF` |  |
| `badge.withdrawn` | `#C4C8CF` |  |
| `badge.finished` | `#81C995` |  |
| `fx.warning` | `#F0B44C` | Контакт, отказ лошади |
| `fx.danger` | `#F28B82` | Травма, поломка |
| `fx.positive` | `#81C995` | Обгон, финиш |
| `fx.neutral` | `#E8EAED` | Новый участок, снят с заезда |
| `fx.glyph` | `#1B1D22` | Символ внутри эффекта |

## Контраст

Порог 3:1 для графики ([WCAG 2.2, 1.4.11](https://www.w3.org/TR/WCAG22/#non-text-contrast)), 4.5:1 для подписей. `build_previews.py --check` пересчитывает пары и падает, если пара ниже порога. Последний прогон — в [`preview/contrast.md`](../symbols/preview/contrast.md).
