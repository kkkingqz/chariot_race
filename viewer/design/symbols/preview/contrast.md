# Контраст «Арены»

Собрано `build_previews.py`. Порог 3:1 для графики, 4.5:1 для подписей.

| Тема | Пара | Отношение | Порог | Итог | Зачем |
|---|---|---|---|---|---|
| light | `arena.wall` ↔ `arena.canvas` | 3.65:1 | 3:1 | ok | Внешний борт виден на фоне |
| light | `arena.kerb` ↔ `arena.infield` | 3.04:1 | 3:1 | ok | Внутренний бортик виден на поле |
| light | `glyph.stoneEdge` ↔ `arena.infield` | 3.04:1 | 3:1 | ok | Спина видна на поле |
| light | `glyph.horse` ↔ `arena.sand` | 3.78:1 | 3:1 | ok | Лошади видны на песке |
| light | `glyph.wheel` ↔ `arena.sand` | 8.43:1 | 3:1 | ok | Колёса видны на песке |
| light | `glyph.meta` ↔ `glyph.stone` | 2.36:1 | 2:1 | ok | Конусы меты на камне (декор, 2:1) |
| light | `glyph.obstacle` ↔ `arena.sand` | 3.74:1 | 3:1 | ok | Препятствие видно на песке |
| light | `glyph.obstacleMark` ↔ `glyph.obstacle` | 4.65:1 | 3:1 | ok | Полосы на препятствии |
| light | `crew.out.edge` ↔ `arena.sand` | 4.87:1 | 3:1 | ok | Выбывший экипаж виден |
| light | `arena.label` ↔ `arena.label.plate` | 16.10:1 | 4.5:1 | ok | Подписи читаются |
| light | `arena.label.secondary` ↔ `arena.label.plate` | 6.05:1 | 4.5:1 | ok | Вторичные подписи читаются |
| light | `crew.red.edge` ↔ `arena.sand` | 7.45:1 | 3:1 | ok | Контур экипажа «red» на песке |
| light | `crew.red.body` ↔ `arena.sand` | 3.85:1 | 3:1 | ok | Кузов «red» на песке |
| light | `crew.blue.edge` ↔ `arena.sand` | 6.95:1 | 3:1 | ok | Контур экипажа «blue» на песке |
| light | `crew.blue.body` ↔ `arena.sand` | 3.63:1 | 3:1 | ok | Кузов «blue» на песке |
| light | `crew.green.edge` ↔ `arena.sand` | 7.53:1 | 3:1 | ok | Контур экипажа «green» на песке |
| light | `crew.green.body` ↔ `arena.sand` | 3.39:1 | 3:1 | ok | Кузов «green» на песке |
| light | `crew.white.edge` ↔ `arena.sand` | 8.43:1 | 3:1 | ok | Контур экипажа «white» на песке |
| light | `badge.injury` ↔ `arena.sand` | 4.67:1 | 3:1 | ok | Значок injury на песке |
| light | `badge.glyph` ↔ `badge.injury` | 5.80:1 | 3:1 | ok | Символ на значке injury |
| light | `badge.refused` ↔ `arena.sand` | 3.74:1 | 3:1 | ok | Значок refused на песке |
| light | `badge.glyph` ↔ `badge.refused` | 4.65:1 | 3:1 | ok | Символ на значке refused |
| light | `badge.contact` ↔ `arena.sand` | 3.74:1 | 3:1 | ok | Значок contact на песке |
| light | `badge.glyph` ↔ `badge.contact` | 4.65:1 | 3:1 | ok | Символ на значке contact |
| light | `badge.exhausted` ↔ `arena.sand` | 4.87:1 | 3:1 | ok | Значок exhausted на песке |
| light | `badge.glyph` ↔ `badge.exhausted` | 6.05:1 | 3:1 | ok | Символ на значке exhausted |
| light | `badge.component_damage` ↔ `arena.sand` | 4.67:1 | 3:1 | ok | Значок component_damage на песке |
| light | `badge.glyph` ↔ `badge.component_damage` | 5.80:1 | 3:1 | ok | Символ на значке component_damage |
| light | `badge.finished` ↔ `arena.sand` | 4.80:1 | 3:1 | ok | Значок finished на песке |
| light | `badge.glyph` ↔ `badge.finished` | 5.95:1 | 3:1 | ok | Символ на значке finished |
| light | `badge.dnf` ↔ `arena.sand` | 4.87:1 | 3:1 | ok | Значок dnf на песке |
| light | `badge.glyph` ↔ `badge.dnf` | 6.05:1 | 3:1 | ok | Символ на значке dnf |
| light | `badge.withdrawn` ↔ `arena.sand` | 4.87:1 | 3:1 | ok | Значок withdrawn на песке |
| light | `badge.glyph` ↔ `badge.withdrawn` | 6.05:1 | 3:1 | ok | Символ на значке withdrawn |
| light | `badge.incapacitated` ↔ `arena.sand` | 4.67:1 | 3:1 | ok | Значок incapacitated на песке |
| light | `badge.glyph` ↔ `badge.incapacitated` | 5.80:1 | 3:1 | ok | Символ на значке incapacitated |
| light | `fx.warning` ↔ `arena.sand` | 3.74:1 | 3:1 | ok | Эффект fx.warning на песке |
| light | `fx.danger` ↔ `arena.sand` | 4.67:1 | 3:1 | ok | Эффект fx.danger на песке |
| light | `fx.positive` ↔ `arena.sand` | 4.80:1 | 3:1 | ok | Эффект fx.positive на песке |
| light | `fx.neutral` ↔ `arena.sand` | 8.43:1 | 3:1 | ok | Эффект fx.neutral на песке |
| light | `fx.glyph` ↔ `fx.warning` | 4.65:1 | 3:1 | ok | Символ в треугольнике отказа |
| dark | `arena.wall` ↔ `arena.canvas` | 4.62:1 | 3:1 | ok | Внешний борт виден на фоне |
| dark | `arena.kerb` ↔ `arena.infield` | 4.07:1 | 3:1 | ok | Внутренний бортик виден на поле |
| dark | `glyph.stoneEdge` ↔ `arena.infield` | 4.07:1 | 3:1 | ok | Спина видна на поле |
| dark | `glyph.horse` ↔ `arena.sand` | 3.68:1 | 3:1 | ok | Лошади видны на песке |
| dark | `glyph.wheel` ↔ `arena.sand` | 7.36:1 | 3:1 | ok | Колёса видны на песке |
| dark | `glyph.meta` ↔ `glyph.stone` | 4.68:1 | 2:1 | ok | Конусы меты на камне (декор, 2:1) |
| dark | `glyph.obstacle` ↔ `arena.sand` | 6.67:1 | 3:1 | ok | Препятствие видно на песке |
| dark | `glyph.obstacleMark` ↔ `glyph.obstacle` | 9.10:1 | 3:1 | ok | Полосы на препятствии |
| dark | `crew.out.edge` ↔ `arena.sand` | 7.36:1 | 3:1 | ok | Выбывший экипаж виден |
| dark | `arena.label` ↔ `arena.label.plate` | 13.99:1 | 4.5:1 | ok | Подписи читаются |
| dark | `arena.label.secondary` ↔ `arena.label.plate` | 6.39:1 | 4.5:1 | ok | Вторичные подписи читаются |
| dark | `crew.red.edge` ↔ `arena.sand` | 8.93:1 | 3:1 | ok | Контур экипажа «red» на песке |
| dark | `crew.red.body` ↔ `arena.sand` | 3.79:1 | 3:1 | ok | Кузов «red» на песке |
| dark | `crew.blue.edge` ↔ `arena.sand` | 9.49:1 | 3:1 | ok | Контур экипажа «blue» на песке |
| dark | `crew.blue.body` ↔ `arena.sand` | 4.25:1 | 3:1 | ok | Кузов «blue» на песке |
| dark | `crew.green.edge` ↔ `arena.sand` | 9.62:1 | 3:1 | ok | Контур экипажа «green» на песке |
| dark | `crew.green.body` ↔ `arena.sand` | 4.92:1 | 3:1 | ok | Кузов «green» на песке |
| dark | `crew.white.edge` ↔ `arena.sand` | 4.68:1 | 3:1 | ok | Контур экипажа «white» на песке |
| dark | `badge.injury` ↔ `arena.sand` | 5.17:1 | 3:1 | ok | Значок injury на песке |
| dark | `badge.glyph` ↔ `badge.injury` | 7.06:1 | 3:1 | ok | Символ на значке injury |
| dark | `badge.refused` ↔ `arena.sand` | 6.67:1 | 3:1 | ok | Значок refused на песке |
| dark | `badge.glyph` ↔ `badge.refused` | 9.10:1 | 3:1 | ok | Символ на значке refused |
| dark | `badge.contact` ↔ `arena.sand` | 6.67:1 | 3:1 | ok | Значок contact на песке |
| dark | `badge.glyph` ↔ `badge.contact` | 9.10:1 | 3:1 | ok | Символ на значке contact |
| dark | `badge.exhausted` ↔ `arena.sand` | 7.36:1 | 3:1 | ok | Значок exhausted на песке |
| dark | `badge.glyph` ↔ `badge.exhausted` | 10.04:1 | 3:1 | ok | Символ на значке exhausted |
| dark | `badge.component_damage` ↔ `arena.sand` | 5.17:1 | 3:1 | ok | Значок component_damage на песке |
| dark | `badge.glyph` ↔ `badge.component_damage` | 7.06:1 | 3:1 | ok | Символ на значке component_damage |
| dark | `badge.finished` ↔ `arena.sand` | 6.31:1 | 3:1 | ok | Значок finished на песке |
| dark | `badge.glyph` ↔ `badge.finished` | 8.61:1 | 3:1 | ok | Символ на значке finished |
| dark | `badge.dnf` ↔ `arena.sand` | 7.36:1 | 3:1 | ok | Значок dnf на песке |
| dark | `badge.glyph` ↔ `badge.dnf` | 10.04:1 | 3:1 | ok | Символ на значке dnf |
| dark | `badge.withdrawn` ↔ `arena.sand` | 7.36:1 | 3:1 | ok | Значок withdrawn на песке |
| dark | `badge.glyph` ↔ `badge.withdrawn` | 10.04:1 | 3:1 | ok | Символ на значке withdrawn |
| dark | `badge.incapacitated` ↔ `arena.sand` | 5.17:1 | 3:1 | ok | Значок incapacitated на песке |
| dark | `badge.glyph` ↔ `badge.incapacitated` | 7.06:1 | 3:1 | ok | Символ на значке incapacitated |
| dark | `fx.warning` ↔ `arena.sand` | 6.67:1 | 3:1 | ok | Эффект fx.warning на песке |
| dark | `fx.danger` ↔ `arena.sand` | 5.17:1 | 3:1 | ok | Эффект fx.danger на песке |
| dark | `fx.positive` ↔ `arena.sand` | 6.31:1 | 3:1 | ok | Эффект fx.positive на песке |
| dark | `fx.neutral` ↔ `arena.sand` | 10.25:1 | 3:1 | ok | Эффект fx.neutral на песке |
| dark | `fx.glyph` ↔ `fx.warning` | 9.10:1 | 3:1 | ok | Символ в треугольнике отказа |
