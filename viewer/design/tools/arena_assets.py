#!/usr/bin/env python3
"""Генерирует глифы стиля «Арена» для chariot_race.

Пишет design/symbols/{crew,track,badges,effects}/*.svg в папку OUT.
Только стандартная библиотека Python.
"""
import math, os, sys

OUT = sys.argv[1] if len(sys.argv) > 1 else 'design'

# ---------- геометрия путей: M L H V A Z, абсолютные ----------
def f(v):
    v = round(v, 2)
    return ('%d' % v) if v == int(v) else ('%g' % v)

def rot_path(cmds, cx, cy, deg):
    """cmds: list of tuples ('M',x,y) ('L',x,y) ('A',rx,ry,xrot,large,sweep,x,y) ('Z',)."""
    a = math.radians(deg); c, s = math.cos(a), math.sin(a)
    def p(x, y):
        dx, dy = x - cx, y - cy
        return cx + dx * c - dy * s, cy + dx * s + dy * c
    out = []
    for t in cmds:
        if t[0] in 'ML':
            out.append((t[0],) + p(t[1], t[2]))
        elif t[0] == 'A':
            x, y = p(t[6], t[7])
            out.append(('A', t[1], t[2], (t[3] + deg) % 360, t[4], t[5], x, y))
        else:
            out.append(t)
    return out

def d_of(cmds):
    s = ''
    for t in cmds:
        if t[0] in 'ML': s += f'{t[0]}{f(t[1])} {f(t[2])}'
        elif t[0] == 'A': s += f'A{f(t[1])} {f(t[2])} {f(t[3])} {t[4]} {t[5]} {f(t[6])} {f(t[7])}'
        else: s += 'Z'
    return s

def capsule(x1, x2, yc, w):
    """Горизонтальная капсула от x1 до x2 толщиной w."""
    r = w / 2
    return f'M{f(x1+r)} {f(yc-r)}H{f(x2-r)}A{f(r)} {f(r)} 0 0 1 {f(x2-r)} {f(yc+r)}H{f(x1+r)}A{f(r)} {f(r)} 0 0 1 {f(x1+r)} {f(yc-r)}Z'

def circle(cx, cy, r):
    return f'M{f(cx)} {f(cy-r)}A{f(r)} {f(r)} 0 0 1 {f(cx)} {f(cy+r)}A{f(r)} {f(r)} 0 0 1 {f(cx)} {f(cy-r)}Z'

def ellipse(cx, cy, rx, ry):
    return f'M{f(cx-rx)} {f(cy)}A{f(rx)} {f(ry)} 0 0 1 {f(cx+rx)} {f(cy)}A{f(rx)} {f(ry)} 0 0 1 {f(cx-rx)} {f(cy)}Z'

def rrect(x1, y1, x2, y2, r):
    return (f'M{f(x1+r)} {f(y1)}H{f(x2-r)}A{f(r)} {f(r)} 0 0 1 {f(x2)} {f(y1+r)}V{f(y2-r)}A{f(r)} {f(r)} 0 0 1 {f(x2-r)} {f(y2)}'
            f'H{f(x1+r)}A{f(r)} {f(r)} 0 0 1 {f(x1)} {f(y2-r)}V{f(y1+r)}A{f(r)} {f(r)} 0 0 1 {f(x1+r)} {f(y1)}Z')

# ---------- элемент глифа: (role, d, kind, width) ----------
# kind: 'fill' — заливка currentColor; 'stroke' — обводка currentColor; 'both' — заливка role + обводка role2
def P(role, d, kind='fill', w=None, edge=None, ew=None):
    return dict(role=role, d=d, kind=kind, w=w, edge=edge, ew=ew)

def svg(title, items, size=48):
    out = [f'<svg xmlns="http://www.w3.org/2000/svg" width="{size}" height="{size}" viewBox="0 0 {size} {size}">', f'  <title>{title}</title>']
    for it in items:
        if it['kind'] == 'fill':
            out.append(f'  <path data-role="{it["role"]}" d="{it["d"]}" fill="currentColor"/>')
            if it['edge']:
                out.append(f'  <path data-role="{it["edge"]}" d="{it["d"]}" fill="none" stroke="currentColor" stroke-width="{f(it["ew"])}" stroke-linecap="round" stroke-linejoin="round"/>')
        else:
            out.append(f'  <path data-role="{it["role"]}" d="{it["d"]}" fill="none" stroke="currentColor" stroke-width="{f(it["w"])}" stroke-linecap="round" stroke-linejoin="round"/>')
    out.append('</svg>')
    return '\n'.join(out) + '\n'

# ---------- части колесницы (смотрит вправо, +x) ----------
CAR = 'M9 17H17A7 7 0 0 1 17 31H9Z'
def wheels():
    return [P('wheel', 'M13 13V35', 'stroke', 2),
            P('wheel', capsule(8.5, 17.5, 12, 3)), P('wheel', capsule(8.5, 17.5, 36, 3))]
def car_and_driver():
    return [P('body', CAR, edge='edge', ew=1.2),
            P('edge', circle(15, 24, 2.8))]
def horse_at(yc, x1=29, x2=40, w=4.4):
    return [P('horse', capsule(x1, x2, yc, w), edge='horseEdge', ew=0.8),
            P('horse', capsule(x2 - 0.5, x2 + 4.5, yc, w * 0.62), edge='horseEdge', ew=0.8)]
def reins(ys, x_end=40):
    return P('rein', ''.join(f'M17 24L{x_end} {f(y)}' for y in ys), 'stroke', 0.7)

GLYPHS = {}  # id -> (folder, title, items, size)
def G(folder, gid, title, items, size=48):
    GLYPHS[(folder, gid)] = (title, items, size)

# --- экипажи ---
G('crew', 'chariot-biga', 'Колесница, две лошади (бига)',
  wheels() + [P('wood', 'M23.5 24H29', 'stroke', 2), P('wood', 'M29 17V31', 'stroke', 1.5)]
  + horse_at(19.5) + horse_at(28.5) + car_and_driver() + [reins([19.5, 28.5])])
G('crew', 'chariot-quadriga', 'Колесница, четыре лошади (квадрига)',
  wheels() + [P('wood', 'M23.5 24H29', 'stroke', 2), P('wood', 'M29 12.5V35.5', 'stroke', 1.5)]
  + horse_at(15) + horse_at(21) + horse_at(27) + horse_at(33) + car_and_driver() + [reins([15, 21, 27, 33])])
G('crew', 'chariot-single', 'Колесница, одна лошадь',
  wheels() + [P('wood', 'M22 20.5H31M22 27.5H31', 'stroke', 1.5)]
  + horse_at(24, 29, 40, 5) + car_and_driver() + [reins([24])])
# разбитая: кузов повёрнут, колесо отлетело
car_rot = d_of(rot_path([('M', 9, 17), ('L', 17, 17), ('A', 7, 7, 0, 0, 1, 17, 31), ('L', 9, 31), ('Z',)], 15, 24, -28))
axle_rot = d_of(rot_path([('M', 13, 13), ('L', 13, 35)], 15, 24, -28))
wheel_rot = d_of(rot_path([('M', 8.5, 34.5), ('L', 17.5, 34.5)], 15, 24, -28))
G('crew', 'chariot-wrecked', 'Разбитая колесница',
  [P('wheel', axle_rot, 'stroke', 2), P('wheel', wheel_rot, 'stroke', 3),
   P('body', car_rot, edge='edge', ew=1.2),
   P('wheel', circle(35, 31, 6), 'stroke', 2), P('wheel', 'M35 25V37M29 31H41', 'stroke', 1.2),
   P('wood', 'M24 17L31 13', 'stroke', 2),
   P('edge', 'M27 22L29.5 21M33 19L35 17.5M38 23L40.5 22.5', 'stroke', 1.2)])
G('crew', 'horse', 'Лошадь без колесницы',
  [P('horseEdge', 'M14 24H8.5', 'stroke', 2.2),
   P('horse', capsule(13, 33, 24, 8), edge='horseEdge', ew=1),
   P('horse', capsule(31.5, 41.5, 24, 5), edge='horseEdge', ew=1),
   P('horseEdge', 'M27 24H36', 'stroke', 1.3),
   P('horseEdge', 'M40 22.2L42.5 21.4M40 25.8L42.5 26.6', 'stroke', 1.1)])
G('crew', 'driver', 'Возничий',
  [P('wood', 'M33 31L41 11', 'stroke', 1.6), P('wood', 'M41 11A6 6 0 0 1 43 19', 'stroke', 1),
   P('body', 'M13 39V33A11 8 0 0 1 35 33V39Z', edge='edge', ew=1.2),
   P('skin', circle(24, 17, 6), edge='edge', ew=1.2),
   P('body', 'M18 15.5A6 6 0 0 1 30 15.5Z'),
   P('edge', 'M18 15.5A6 6 0 0 1 30 15.5Z', 'stroke', 1.2),
   P('edge', 'M18 33V39M30 33V39', 'stroke', 1)])

# --- трасса ---
CONES = [(16, 22, 13.5), (24, 30.5, 9), (32, 22, 14.5)]  # (x, base_y_offset?, apex_y)
meta_items = [P('stone', ellipse(24, 33, 16, 6), edge='stoneEdge', ew=1.2),
              P('stoneEdge', 'M10 33.5A14 4 0 0 0 38 33.5', 'stroke', 0.8)]
for x, _, ay in CONES:
    meta_items.append(P('meta', f'M{x-3.6} 33L{x} {ay}L{x+3.6} 33Z', edge='metaEdge', ew=1))
G('track', 'meta', 'Мета, поворотный столб', meta_items)
G('track', 'obstacle', 'Препятствие',
  [P('obstacle', rrect(8, 18, 40, 30, 2), edge='obstacleEdge', ew=1.2),
   P('obstacleMark', 'M15 18H19L15 30H11ZM23 18H27L23 30H19ZM31 18H35L31 30H27Z'),
   P('obstacleEdge', rrect(8, 18, 40, 30, 2), 'stroke', 1.2),
   P('wood', 'M12 30V36M36 30V36', 'stroke', 2)])
# проще: диагонали в квадрате 10..38
lines = []
for k in range(4, 56, 6):
    # линия x + y = 48 - 28 + k  -> от левого/нижнего края до верхнего/правого
    c = 20 + k
    x1, y1 = max(10, c - 38), min(38, c - 10)
    x2, y2 = min(38, c - 10), max(10, c - 38)
    if x2 - x1 > 1: lines.append(f'M{f(x1)} {f(y1)}L{f(x2)} {f(y2)}')
G('track', 'section-rough', 'Участок «неровно»',
  [P('sand', rrect(10, 10, 38, 38, 2), edge='sandLine', ew=1), P('sandHatch', ''.join(lines), 'stroke', 1.6),
   P('sandLine', rrect(10, 10, 38, 38, 2), 'stroke', 1)])
G('track', 'section-narrow', 'Участок «узко»',
  [P('sand', rrect(8, 12, 40, 36, 2), edge='sandLine', ew=1),
   P('stone', 'M8 12H40L33 19H15Z', edge='stoneEdge', ew=1), P('stone', 'M8 36H40L33 29H15Z', edge='stoneEdge', ew=1),
   P('sandLine', 'M10 24H38', 'stroke', 1)])
check = ''
for i in range(3):
    for j in range(2):
        if (i + j) % 2 == 0:
            check += f'M{15+i*6} {9+j*6}H{21+i*6}V{15+j*6}H{15+i*6}Z'
G('track', 'finish-flag', 'Старт и финиш',
  [P('wood', 'M14 41V8', 'stroke', 2.2),
   P('startLight', 'M15 9H33V21H15Z'), P('startDark', check),
   P('startDark', 'M15 9H33V21H15Z', 'stroke', 1)])
eggs = ''.join(ellipse(10 + 4.67 * i, 22, 1.7, 2.6) for i in range(7))
G('track', 'lap-counter', 'Счётчик кругов (яйца на спине)',
  [P('stone', rrect(5, 27, 43, 31, 1), edge='stoneEdge', ew=1),
   P('stone', 'M7 27V17H41V27', 'stroke', 1.6), P('stoneEdge', 'M7 27V17H41V27', 'stroke', 0.6),
   P('meta', eggs, edge='metaEdge', ew=0.8)])
G('track', 'mappa', 'Мáппа: платок, которым дают старт',
  [P('wood', 'M12 10L18 14', 'stroke', 1.6),
   P('cloth', 'M17 13L33 11A8 8 0 0 0 37 20L35 33A8 8 0 0 1 28 36L20 37A6 6 0 0 0 17 28Z', edge='clothEdge', ew=1.1),
   P('clothEdge', 'M22 17L30 16M21 23L31 22M22 30L29 30', 'stroke', 0.9)])

# --- значки 16x16: круг рисует сцена, тут только символ (роль badgeGlyph) ---
BADGES = {
 'injury':           ('Травма', [P('badgeGlyph', 'M8 4V12M4 8H12', 'stroke', 2)]),
 'refused':          ('Лошадь отказывается идти', [P('badgeGlyph', 'M8 3.8V8.6', 'stroke', 2), P('badgeGlyph', circle(8, 11.8, 1.3))]),
 'contact':          ('Контакт', [P('badgeGlyph', 'M8 3V5.5M8 10.5V13M3 8H5.5M10.5 8H13M4.5 4.5L6.2 6.2M9.8 9.8L11.5 11.5M11.5 4.5L9.8 6.2M6.2 9.8L4.5 11.5', 'stroke', 1.6)]),
 'exhausted':        ('Усталость', [P('badgeGlyph', 'M8 2.8L11.2 8.4A3.7 3.7 0 1 1 4.8 8.4Z')]),
 'component_damage': ('Поломка колесницы', [P('badgeGlyph', 'M8 3.5A4.5 4.5 0 1 1 3.5 8', 'stroke', 1.6), P('badgeGlyph', 'M8 8V3.5M8 8L11.2 11.2M8 8H3.5', 'stroke', 1.2), P('badgeGlyph', 'M3 3L5.5 5.5', 'stroke', 1.4)]),
 'finished':         ('Финишировал', [P('badgeGlyph', 'M4 4H8V8H4ZM8 8H12V12H8Z'), P('badgeGlyph', 'M4 4H12V12H4Z', 'stroke', 1)]),
 'dnf':              ('Сошёл', [P('badgeGlyph', 'M5 5H11V11H5Z')]),
 'withdrawn':        ('Снят с заезда', [P('badgeGlyph', 'M3.5 8H10.5M8 5.5L10.5 8L8 10.5', 'stroke', 1.8), P('badgeGlyph', 'M12.5 4V12', 'stroke', 1.8)]),
 'incapacitated':    ('Возничий выбыл', [P('badgeGlyph', circle(4.3, 8.8, 1.6)), P('badgeGlyph', 'M7 9H12.5', 'stroke', 2), P('badgeGlyph', 'M3 12.3H13', 'stroke', 1)]),
}
for bid, (t, items) in BADGES.items():
    G('badges', bid, t, items, 16)

# --- эффекты 48x48, центр = точка события ---
def rays(cx, cy, r1, r2, n, rot=0):
    s = ''
    for i in range(n):
        a = math.radians(i * 360 / n + rot)
        s += f'M{f(cx+r1*math.cos(a))} {f(cy+r1*math.sin(a))}L{f(cx+r2*math.cos(a))} {f(cy+r2*math.sin(a))}'
    return s
leaves = ''
for side in (-1, 1):
    for i in range(6):
        a = math.radians(110 + i * 26) if side < 0 else math.radians(70 - i * 26)
        cx, cy = 24 + 15 * math.cos(a), 26 + 15 * math.sin(a)
        leaves += circle(cx, cy, 2.6)
EFFECTS = {
 'contact':           ('Контакт', [P('fxWarning', rays(24, 24, 9, 18, 10, 18), 'stroke', 2.4), P('fxWarning', circle(24, 24, 5))]),
 'pass_completed':    ('Обгон', [P('fxPositive', 'M10 34A15 15 0 0 1 34 17', 'stroke', 2.4), P('fxPositive', 'M27 14L35.5 16L32.5 24', 'stroke', 2.4)]),
 'started':           ('Старт', GLYPHS[('track','mappa')][1]),
 'finish_crossed':    ('Финиш', GLYPHS[('track','finish-flag')][1]),
 'horse_refused':     ('Лошадь отказалась', [P('fxWarning', 'M24 9L39 36H9Z', edge='fxWarning', ew=2.4), P('fxGlyph', 'M24 18V27', 'stroke', 2.6), P('fxGlyph', circle(24, 31.5, 1.6))]),
 'injury_sustained':  ('Травма', [P('fxDanger', circle(24, 24, 13), 'stroke', 2.4), P('fxDanger', 'M24 17V31M17 24H31', 'stroke', 3)]),
 'component_failure': ('Поломка', [P('fxDanger', 'M24 13A11 11 0 1 1 13 24', 'stroke', 2.4), P('fxDanger', 'M24 24V13M24 24L31.5 31.5', 'stroke', 1.8), P('fxDanger', 'M10 10L14.5 14.5M15 7L16.5 11M7 15L11 16.5', 'stroke', 1.8)]),
 'crew_withdrawn':    ('Снят с заезда', [P('fxNeutral', 'M10 24H32M26 17L33 24L26 31', 'stroke', 2.6), P('fxNeutral', 'M38 12V36', 'stroke', 2.6)]),
 'section_entered':   ('Новый участок', [P('fxNeutral', 'M18 14L28 24L18 34', 'stroke', 2.4), P('fxNeutral', 'M26 14L36 24L26 34', 'stroke', 1.4)]),
 'completed':         ('Заезд завершён', [P('meta', leaves, edge='metaEdge', ew=0.8), P('fxPositive', 'M18 40H30', 'stroke', 2)]),
}
for eid, (t, items) in EFFECTS.items():
    G('effects', eid, t, items, 48)

if __name__ == '__main__':
    n = 0
    for (folder, gid), (title, items, size) in GLYPHS.items():
        d = os.path.join(OUT, 'symbols', folder)
        os.makedirs(d, exist_ok=True)
        open(os.path.join(d, gid + '.svg'), 'w').write(svg(title, items, size)); n += 1
    print(f'{n} files')
