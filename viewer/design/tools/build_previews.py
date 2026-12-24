#!/usr/bin/env python3
"""Проверка и превью глифов стиля «Арена» (chariot_race).

  python3 design/tools/build_previews.py --check   # формат SVG + контраст, код 1 при ошибке
  python3 design/tools/build_previews.py           # то же + пересборка превью в design/symbols/preview/

Только стандартная библиотека Python. Образец — design/tools/build_previews.py из wspinger.
"""
import math, os, re, sys
import xml.etree.ElementTree as ET

HERE = os.path.dirname(os.path.abspath(__file__))
DESIGN = os.path.dirname(HERE)
SYM = os.path.join(DESIGN, 'symbols')
TOKENS = os.path.join(DESIGN, 'tokens', 'RaceColors.md')
PREVIEW = os.path.join(SYM, 'preview')
NS = '{http://www.w3.org/2000/svg}'

FOLDERS = {'crew': 48, 'track': 48, 'effects': 48, 'badges': 16}
REQUIRED = {
    'crew': ['chariot-biga', 'chariot-quadriga', 'chariot-single', 'chariot-wrecked', 'horse', 'driver'],
    'track': ['meta', 'obstacle', 'section-rough', 'section-narrow', 'finish-flag', 'lap-counter', 'mappa'],
    # метки и события протокола race-presentation/1 (docs/contracts/PRESENTATION.md) + состояния экипажа
    'badges': ['injury', 'refused', 'contact', 'exhausted', 'component_damage', 'finished', 'dnf', 'withdrawn', 'incapacitated'],
    'effects': ['started', 'section_entered', 'pass_completed', 'contact', 'horse_refused', 'injury_sustained',
                'component_failure', 'crew_withdrawn', 'finish_crossed', 'completed'],
}
FACTIONS = ['red', 'blue', 'green', 'white']
CREW_ROLES = {'body', 'edge'}
FX_ROLES = {'fxWarning': 'fx.warning', 'fxDanger': 'fx.danger', 'fxPositive': 'fx.positive', 'fxNeutral': 'fx.neutral', 'fxGlyph': 'fx.glyph'}
PATH_ATTRS = {'d', 'data-role', 'fill', 'stroke', 'stroke-width', 'stroke-linecap', 'stroke-linejoin'}
ARGS = {'M': 2, 'L': 2, 'H': 1, 'V': 1, 'A': 7, 'Z': 0}

# ---------------- токены ----------------
def load_tokens():
    text = open(TOKENS, encoding='utf-8').read()
    themes, cur = {}, None
    for line in text.splitlines():
        if line.startswith('## Светлая тема'): cur = 'light'; themes[cur] = {}
        elif line.startswith('## Тёмная тема'): cur = 'dark'; themes[cur] = {}
        elif line.startswith('## '): cur = None
        elif cur:
            m = re.match(r'\|\s*`([^`]+)`\s*\|\s*`(#[0-9A-Fa-f]{6})`', line)
            if m: themes[cur][m.group(1)] = m.group(2).upper()
    return themes

def role_token(role, faction='red'):
    if role in CREW_ROLES: return f'crew.{faction}.{role}'
    if role == 'badgeGlyph': return 'badge.glyph'
    if role in FX_ROLES: return FX_ROLES[role]
    return f'glyph.{role}'

# ---------------- формат SVG ----------------
def tokenize(d):
    return re.findall(r'[A-Za-z]|-?\d*\.?\d+(?:e-?\d+)?', d)

def check_d(d, where, errs):
    toks = tokenize(d)
    i = 0
    if not toks or toks[0] != 'M': errs.append(f'{where}: d должен начинаться с M')
    while i < len(toks):
        c = toks[i]
        if not c.isalpha(): errs.append(f'{where}: число без команды: {c}'); return
        if c not in ARGS: errs.append(f'{where}: команда {c} не разрешена (только M L H V A Z, заглавные)'); return
        n = ARGS[c]; args = toks[i+1:i+1+n]
        if len(args) != n or any(a.isalpha() for a in args): errs.append(f'{where}: у {c} должно быть {n} чисел'); return
        if c == 'A' and (args[3] not in ('0', '1') or args[4] not in ('0', '1')):
            errs.append(f'{where}: флаги дуги должны быть ровно 0 или 1')
        i += 1 + n

def load_glyph(path):
    root = ET.parse(path).getroot()
    paths = []
    for el in root:
        if el.tag == NS + 'path':
            paths.append(dict(el.attrib))
    return root, paths

def check_files(themes):
    errs = []
    known_roles = set()
    for t in themes['light']:
        if t.startswith('glyph.'): known_roles.add(t[6:])
    known_roles |= CREW_ROLES | {'badgeGlyph'} | set(FX_ROLES)
    for folder, size in FOLDERS.items():
        d = os.path.join(SYM, folder)
        have = sorted(f[:-4] for f in os.listdir(d) if f.endswith('.svg')) if os.path.isdir(d) else []
        for need in REQUIRED[folder]:
            if need not in have: errs.append(f'{folder}/{need}.svg: нет файла')
        for gid in have:
            where = f'{folder}/{gid}.svg'
            try:
                root, _ = load_glyph(os.path.join(d, gid + '.svg'))
            except ET.ParseError as e:
                errs.append(f'{where}: не разбирается: {e}'); continue
            if root.get('viewBox') != f'0 0 {size} {size}': errs.append(f'{where}: viewBox должен быть 0 0 {size} {size}')
            titles = [el for el in root if el.tag == NS + 'title']
            if len(titles) != 1 or not (titles[0].text or '').strip(): errs.append(f'{where}: нужен один непустой <title>')
            for el in root:
                if el.tag not in (NS + 'title', NS + 'path'): errs.append(f'{where}: элемент {el.tag.replace(NS, "")} не разрешён')
                if el.tag != NS + 'path': continue
                extra = set(el.attrib) - PATH_ATTRS
                if extra: errs.append(f'{where}: атрибуты не разрешены: {", ".join(sorted(extra))}')
                role = el.get('data-role')
                if role not in known_roles: errs.append(f'{where}: неизвестная data-role "{role}"')
                if folder == 'badges' and role != 'badgeGlyph': errs.append(f'{where}: в значке только data-role="badgeGlyph"')
                for a in ('fill', 'stroke'):
                    v = el.get(a)
                    if v is not None and v not in ('currentColor', 'none'): errs.append(f'{where}: {a} только currentColor или none')
                if el.get('fill') == 'none' and el.get('stroke') != 'currentColor': errs.append(f'{where}: путь без заливки и без обводки')
                check_d(el.get('d', ''), where, errs)
    return errs

# ---------------- контраст ----------------
def lum(h):
    r, g, b = (int(h[i:i+2], 16) / 255 for i in (1, 3, 5))
    f = lambda c: c / 12.92 if c <= 0.03928 else ((c + 0.055) / 1.055) ** 2.4
    return 0.2126 * f(r) + 0.7152 * f(g) + 0.0722 * f(b)

def ratio(a, b):
    la, lb = lum(a), lum(b)
    return (max(la, lb) + 0.05) / (min(la, lb) + 0.05)

def pairs():
    P = [('arena.wall', 'arena.canvas', 3, 'Внешний борт виден на фоне'),
         ('arena.kerb', 'arena.infield', 3, 'Внутренний бортик виден на поле'),
         ('glyph.stoneEdge', 'arena.infield', 3, 'Спина видна на поле'),
         ('glyph.horse', 'arena.sand', 3, 'Лошади видны на песке'),
         ('glyph.wheel', 'arena.sand', 3, 'Колёса видны на песке'),
         ('glyph.meta', 'glyph.stone', 2, 'Конусы меты на камне (декор, 2:1)'),
         ('glyph.obstacle', 'arena.sand', 3, 'Препятствие видно на песке'),
         ('glyph.obstacleMark', 'glyph.obstacle', 3, 'Полосы на препятствии'),
         ('crew.out.edge', 'arena.sand', 3, 'Выбывший экипаж виден'),
         ('arena.label', 'arena.label.plate', 4.5, 'Подписи читаются'),
         ('arena.label.secondary', 'arena.label.plate', 4.5, 'Вторичные подписи читаются')]
    for fac in FACTIONS:
        P.append((f'crew.{fac}.edge', 'arena.sand', 3, f'Контур экипажа «{fac}» на песке'))
        if fac != 'white':
            P.append((f'crew.{fac}.body', 'arena.sand', 3, f'Кузов «{fac}» на песке'))
    for b in REQUIRED['badges']:
        P.append((f'badge.{b}', 'arena.sand', 3, f'Значок {b} на песке'))
        P.append(('badge.glyph', f'badge.{b}', 3, f'Символ на значке {b}'))
    for fx in ('fx.warning', 'fx.danger', 'fx.positive', 'fx.neutral'):
        P.append((fx, 'arena.sand', 3, f'Эффект {fx} на песке'))
    P.append(('fx.glyph', 'fx.warning', 3, 'Символ в треугольнике отказа'))
    return P

def check_contrast(themes):
    errs, rows = [], []
    for theme in ('light', 'dark'):
        t = themes[theme]
        for a, b, th, why in pairs():
            if a not in t or b not in t:
                errs.append(f'{theme}: нет токена {a if a not in t else b}'); continue
            r = ratio(t[a], t[b])
            ok = r >= th
            rows.append((theme, a, b, r, th, ok, why))
            if not ok: errs.append(f'{theme}: {a} {t[a]} ↔ {b} {t[b]} = {r:.2f}:1, нужно {th}:1 ({why})')
    return errs, rows

# ---------------- превью ----------------
def glyph_svg(folder, gid, T, faction='red', x=0, y=0, scale=1.0, rot=0.0, size=None):
    _, paths = load_glyph(os.path.join(SYM, folder, gid + '.svg'))
    size = size or FOLDERS[folder]
    s = f'<g transform="translate({x:.2f} {y:.2f}) rotate({rot:.1f}) scale({scale:.3f}) translate({-size/2} {-size/2})">'
    for p in paths:
        col = T[role_token(p['data-role'], faction)]
        if p.get('fill') == 'currentColor':
            s += f'<path d="{p["d"]}" fill="{col}"/>'
        else:
            s += (f'<path d="{p["d"]}" fill="none" stroke="{col}" stroke-width="{p.get("stroke-width", "2")}" '
                  f'stroke-linecap="round" stroke-linejoin="round"/>')
    return s + '</g>'

def badge_svg(bid, T, x, y, r=6):
    s = f'<circle cx="{x:.1f}" cy="{y:.1f}" r="{r+1.5}" fill="{T["badge.halo"]}"/><circle cx="{x:.1f}" cy="{y:.1f}" r="{r}" fill="{T["badge." + bid]}"/>'
    return s + glyph_svg('badges', bid, T, x=x, y=y, scale=r * 2 / 16 * 0.95)

FONT = 'font-family="Outfit, Inter, system-ui, sans-serif"'

def title_of(folder, gid):
    root, _ = load_glyph(os.path.join(SYM, folder, gid + '.svg'))
    return [el for el in root if el.tag == NS + 'title'][0].text

def catalog(theme, T):
    W, tile, cols = 960, 112, 8
    sections = [('Экипажи', 'crew'), ('Трасса', 'track'), ('Значки', 'badges'), ('Эффекты', 'effects')]
    body, y = '', 24
    body += f'<text x="24" y="{y+16}" font-size="22" font-weight="700" fill="{T["arena.label"]}" {FONT}>chariot_race · «Арена» · {"светлая" if theme == "light" else "тёмная"} тема</text>'
    y += 44
    for name, folder in sections:
        body += f'<text x="24" y="{y+14}" font-size="15" font-weight="600" fill="{T["arena.label.secondary"]}" {FONT}>{name}</text>'
        y += 24
        for i, gid in enumerate(REQUIRED[folder]):
            cx = 24 + (i % cols) * tile + tile / 2
            cy = y + (i // cols) * (tile + 18) + tile / 2
            bg = T['arena.sand']
            body += f'<rect x="{cx-tile/2+4}" y="{cy-tile/2+4}" width="{tile-8}" height="{tile-8}" rx="10" fill="{bg}"/>'
            if folder == 'badges':
                body += badge_svg(gid, T, cx, cy, 22)
            else:
                body += glyph_svg(folder, gid, T, x=cx, y=cy, scale=1.75)
            body += f'<text x="{cx}" y="{cy+tile/2+12}" font-size="10" fill="{T["arena.label.secondary"]}" text-anchor="middle" {FONT}>{gid}</text>'
        rows = (len(REQUIRED[folder]) + cols - 1) // cols
        y += rows * (tile + 18) + 12
    # партии
    body += f'<text x="24" y="{y+14}" font-size="15" font-weight="600" fill="{T["arena.label.secondary"]}" {FONT}>Партии и выбывший экипаж</text>'
    y += 24
    for i, fac in enumerate(FACTIONS + ['out']):
        cx = 24 + i * tile + tile / 2; cy = y + tile / 2
        body += f'<rect x="{cx-tile/2+4}" y="{cy-tile/2+4}" width="{tile-8}" height="{tile-8}" rx="10" fill="{T["arena.sand"]}"/>'
        gid = 'chariot-wrecked' if fac == 'out' else 'chariot-biga'
        body += glyph_svg('crew', gid, T, faction=fac, x=cx, y=cy, scale=1.75)
        label = {'red': 'красные', 'blue': 'синие', 'green': 'зелёные', 'white': 'белые', 'out': 'выбыл'}[fac]
        body += f'<text x="{cx}" y="{cy+tile/2+12}" font-size="10" fill="{T["arena.label.secondary"]}" text-anchor="middle" {FONT}>{label}</text>'
    y += tile + 30
    return f'<svg xmlns="http://www.w3.org/2000/svg" width="{W}" height="{y}" viewBox="0 0 {W} {y}"><rect width="{W}" height="{y}" fill="{T["arena.canvas"]}"/>{body}</svg>\n'

# ---- демонстрационная сцена: вся арена ----
C1, C2, CY, RIN, LANE, NL = (150, 480, 160, 50, 16, 4)
ROUT = RIN + LANE * NL
def lane_r(l): return RIN + LANE / 2 + LANE * l
def track_d(r):
    return f'M{C1} {CY-r}H{C2}A{r} {r} 0 0 1 {C2} {CY+r}H{C1}A{r} {r} 0 0 1 {C1} {CY-r}Z'
def pos(seg, v, lane):
    r = lane_r(lane)
    if seg == 'bot': return v, CY + r, 0
    if seg == 'top': return v, CY - r, 180
    c = C2 if seg == 'right' else C1
    th = math.radians(v)
    return c + r * math.cos(th), CY + r * math.sin(th), math.degrees(math.atan2(-math.cos(th), math.sin(th)))

SCENE_CREWS = [  # glyph, faction, place, badges
    ('chariot-quadriga', 'red',   ('right', 25, 0), []),
    ('chariot-biga',     'blue',  ('right', 56, 1), ['contact']),
    ('chariot-biga',     'green', ('right', 72, 2), ['contact']),
    ('chariot-biga',     'white', ('bot', 395, 1), []),
    ('chariot-single',   'green', ('bot', 300, 3), ['exhausted']),
    ('chariot-biga',     'red',   ('bot', 210, 0), ['injury']),
    ('chariot-wrecked',  'out',   ('top', 235, 2), ['component_damage']),
]

def scene(theme, T):
    W, H = 640, 320
    s = f'<svg xmlns="http://www.w3.org/2000/svg" width="{W}" height="{H}" viewBox="0 0 {W} {H}"><rect width="{W}" height="{H}" fill="{T["arena.canvas"]}"/>'
    s += f'<path d="{track_d(ROUT)}" fill="{T["arena.sand"]}"/>'
    s += f'<path d="{track_d(RIN)}" fill="{T["arena.infield"]}"/>'
    # неровно: верхняя прямая, x 300..380, в цвете участка (H5, ADR-0027)
    s += f'<path d="M300 {CY-ROUT}H380V{CY-RIN}H300Z" fill="{T["section.rough"]}"/>'
    # узко: нижняя прямая около x 420..482, в цвете участка
    s += f'<path d="M420 {CY+RIN}H482V{CY+ROUT}H420Z" fill="{T["section.narrow"]}"/>'
    s += f'<clipPath id="rough-{theme}"><path d="M300 {CY-ROUT}H380V{CY-RIN}H300Z"/></clipPath><g clip-path="url(#rough-{theme})">'
    for k in range(-12, 30):
        x = 300 + k * 6
        s += f'<path d="M{x} {CY-RIN}L{x+64} {CY-ROUT}" stroke="{T["section.rough.hatch"]}" stroke-width="1.6"/>'
    s += '</g>'
    # узко: нижняя прямая около x 440: клинья от бортов
    for k in range(1, NL):
        s += f'<path d="{track_d(RIN + LANE * k)}" fill="none" stroke="{T["arena.sand.line"]}" stroke-width="0.8" stroke-dasharray="6 5"/>'
    s += f'<path d="M420 {CY+ROUT}L444 {CY+ROUT-12}H470L482 {CY+ROUT}Z" fill="{T["glyph.stone"]}" stroke="{T["glyph.stoneEdge"]}" stroke-width="1"/>'
    s += f'<path d="{track_d(ROUT)}" fill="none" stroke="{T["arena.wall"]}" stroke-width="3"/>'
    s += f'<path d="{track_d(RIN)}" fill="none" stroke="{T["arena.kerb"]}" stroke-width="1.5"/>'
    # спина
    s += f'<rect x="{C1}" y="{CY-8}" width="{C2-C1}" height="16" rx="3" fill="{T["glyph.stone"]}" stroke="{T["glyph.stoneEdge"]}" stroke-width="1"/>'
    s += glyph_svg('track', 'lap-counter', T, x=(C1 + C2) / 2 - 40, y=CY - 2, scale=0.7)
    s += glyph_svg('track', 'lap-counter', T, x=(C1 + C2) / 2 + 40, y=CY - 2, scale=0.7)
    for mx in (C1, C2):
        s += glyph_svg('track', 'meta', T, x=mx, y=CY - 6, scale=0.8)
    # старт/финиш: шахматка на нижней прямой у x=250
    for i in range(int(ROUT - RIN) // 4):
        for j in range(2):
            col = T['glyph.startDark'] if (i + j) % 2 == 0 else T['glyph.startLight']
            s += f'<rect x="{250+j*4}" y="{CY+RIN+i*4}" width="4" height="4" fill="{col}"/>'
    # препятствие
    ox, oy, _ = pos('top', 440, 1)
    s += glyph_svg('track', 'obstacle', T, x=ox, y=oy, scale=0.55)
    # эффекты
    a = pos(*SCENE_CREWS[1][2]); b = pos(*SCENE_CREWS[2][2])
    s += glyph_svg('effects', 'contact', T, x=(a[0] + b[0]) / 2, y=(a[1] + b[1]) / 2, scale=0.75)
    p1 = pos('bot', 365, 1)
    s += glyph_svg('effects', 'pass_completed', T, x=p1[0], y=p1[1] - 4, scale=0.6)
    # экипажи
    for gid, fac, p, badges in SCENE_CREWS:
        x, y, h = pos(*p)
        s += glyph_svg('crew', gid, T, faction=fac, x=x, y=y, rot=h, scale=0.75)
        for k, bid in enumerate(badges):
            s += badge_svg(bid, T, x + 13 + k * 15, y - 13, 6)
    # подпись
    s += f'<rect x="{(C1+C2)/2-48}" y="{CY+18}" width="96" height="20" rx="10" fill="{T["arena.label.plate"]}"/>'
    s += f'<text x="{(C1+C2)/2}" y="{CY+32}" font-size="11" font-weight="600" fill="{T["arena.label"]}" text-anchor="middle" {FONT}>Круг 2 из 7</text>'
    return s + '</svg>\n'

def write_contrast(rows):
    out = ['# Контраст «Арены»', '', 'Собрано `build_previews.py`. Порог 3:1 для графики, 4.5:1 для подписей.', '',
           '| Тема | Пара | Отношение | Порог | Итог | Зачем |', '|---|---|---|---|---|---|']
    for theme, a, b, r, th, ok, why in rows:
        out.append(f'| {theme} | `{a}` ↔ `{b}` | {r:.2f}:1 | {th}:1 | {"ok" if ok else "НИЖЕ"} | {why} |')
    open(os.path.join(PREVIEW, 'contrast.md'), 'w', encoding='utf-8').write('\n'.join(out) + '\n')

def main():
    themes = load_tokens()
    errs = check_files(themes)
    cerrs, rows = check_contrast(themes)
    errs += cerrs
    if '--check' not in sys.argv:
        os.makedirs(PREVIEW, exist_ok=True)
        for theme in ('light', 'dark'):
            T = themes[theme]
            open(os.path.join(PREVIEW, f'catalog-{theme}.svg'), 'w', encoding='utf-8').write(catalog(theme, T))
            open(os.path.join(PREVIEW, f'scene-{theme}.svg'), 'w', encoding='utf-8').write(scene(theme, T))
        write_contrast(rows)
    for e in errs: print('ОШИБКА', e)
    n = sum(len(v) for v in REQUIRED.values())
    print(f'{"FAIL" if errs else "OK"}: {n} символов, {len(rows)} пар контраста, ошибок {len(errs)}')
    return 1 if errs else 0

if __name__ == '__main__':
    sys.exit(main())
