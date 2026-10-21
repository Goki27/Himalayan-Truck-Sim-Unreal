"""Sign layout from the KIT (no Blender needed): turns text / arrows into parts of the kit meshes (frame + glyph / arrow / word instances) and into world instance transforms.
Reads <kit_dir>/kit_manifest.json (written by Tools/blender/make_sign_kit.py) and optionally words_manifest.json (Hindi word meshes).

A sign record (see Docs/ROAD_SIGNS.md):  {type, w, h, frame, bottom, parts: [{mesh, u, v, s}], lines: [...]}
  frame  kit mesh of the board (Frame_* with posts for roadside signs, Shield_* for route shields); pivot = foot of the post(s)
  parts  instances in the sign's local frame: x = face_x + raise in front of the pivot, u along the board to the RIGHT (+Y in Blender, seen from the front), v height above the pivot (ground),
         uniform scale s (glyphs: cap height in m, arrows: height in m, words: em in m)
World: p = pivot + (face_x + raise) * f + u * r + v * z   with f = (cos yaw, sin yaw) the direction the face points to and r = (sin yaw, -cos yaw) (game axes x east, y south, = Unreal)."""
import json, math, os, unicodedata


class Kit:
    def __init__(self, kit_dir, words=None):
        self.dir = kit_dir
        m = json.load(open(os.path.join(kit_dir, 'kit_manifest.json'), encoding='utf-8'))
        self.m = m
        self.face_x = m['face_x']; self.raise_ = m['raise_']; self.off = self.face_x + self.raise_
        self.glyphs = m['glyphs']; self.space = m['space_advance']
        self.frames = sorted(m['frames'], key=lambda f: (f['w'], f['h']))
        self.plates = sorted(m['plates'], key=lambda f: (f['w'], f['h']))
        self.shields = m['shields']
        self.arrows = m['arrows']
        self.widths = sorted({f['w'] for f in self.frames}); self.heights = sorted({f['h'] for f in self.frames})
        self.words = {}
        wp = words or os.path.join(kit_dir, 'words_manifest.json')
        if os.path.exists(wp): self.words = json.load(open(wp, encoding='utf-8'))

    # ---------------------------------------------------------------- text
    @staticmethod
    def clean(text):
        """Latin text the kit can set: diacritics stripped, anything else dropped."""
        t = unicodedata.normalize('NFKD', text or '')
        t = ''.join(c for c in t if not unicodedata.combining(c))
        return ''.join(c for c in t if c == ' ' or c in __import__('string').ascii_letters or c in '0123456789.-\'/()&,').strip()

    def adv(self, ch):
        return self.space if ch == ' ' else self.glyphs[ch]['advance']

    def extent(self, text):
        """(ink_left, ink_right, advance) of a text at cap height 1 (origin = baseline-left of the first advance box)."""
        pen = 0.0; left = None; right = 0.0
        for ch in text:
            if ch != ' ':
                g = self.glyphs[ch]
                if left is None: left = pen + g['ink'][0]
                right = pen + g['ink'][1]
            pen += self.adv(ch)
        return (left or 0.0), right, pen

    def width(self, text, cap, scale=1.0):
        l, r, _ = self.extent(text)
        return (r - l) * cap * scale

    def put_text(self, parts, text, cap, scale, u_anchor, v_base, align, black=False, maxw=None):
        """Glyph instances for text. align 'l' (ink starts at u_anchor), 'r' (ink ends there), 'c' centred. Returns the ink width. maxw: the cap is reduced to fit."""
        l, r, _ = self.extent(text)
        s = cap * scale
        if maxw is not None and (r - l) * s > maxw: s = maxw / (r - l)
        wid = (r - l) * s
        u0 = u_anchor - l * s if align == 'l' else (u_anchor - r * s if align == 'r' else u_anchor - (l + r) / 2 * s)
        pen = 0.0
        for ch in text:
            if ch != ' ':
                g = self.glyphs[ch]
                mesh = g['mesh_black'] if (black and 'mesh_black' in g) else g['mesh']
                parts.append(dict(mesh=mesh, u=round(u0 + pen * s, 4), v=round(v_base, 4), s=round(s, 4)))
            pen += self.adv(ch)
        return wid

    def word(self, key):
        return self.words.get(key)

    def put_word(self, parts, key, em, u_anchor, v_base, align, maxw=None):
        w = self.words[key]
        l, r = w['ink'][0], w['ink'][1]
        s = em
        if maxw is not None and (r - l) * s > maxw: s = maxw / (r - l)
        wid = (r - l) * s
        u0 = u_anchor - l * s if align == 'l' else (u_anchor - r * s if align == 'r' else u_anchor - (l + r) / 2 * s)
        parts.append(dict(mesh=w['mesh'], u=round(u0, 4), v=round(v_base, 4), s=round(s, 4)))
        return wid

    def put_arrow(self, parts, kind, size, u, v):
        parts.append(dict(mesh=self.arrows[kind]['mesh'], u=round(u, 4), v=round(v, 4), s=round(size, 4)))

    # ---------------------------------------------------------------- frames
    def frame_for(self, w, h):
        """Smallest frame with width >= w and exactly the height h (heights come from the layouts)."""
        cands = [f for f in self.frames if f['w'] >= w - 1e-6 and abs(f['h'] - h) < 1e-6]
        return cands[0] if cands else None

    def shield_for(self, family, w):
        c = [s for s in self.shields if s['family'] == family and s['w'] >= w - 1e-6]
        return sorted(c, key=lambda s: s['w'])[0] if c else None


# ================================================================================ layouts
MAX_W = 4.8
# v2 (2026-10-21): direction boards about 15 % smaller than v1 (v1: cap 0.27, Hindi em 0.28, arrow 0.42, heights 1.05 / 1.45 / 1.65 / 2.30 / 3.25) because they read large next to a 7 m carriageway;
# letters stay above the 200 mm that IRC:67 asks for hill roads (cap 0.25 m, Hindi em 0.26 m).
DIR_CAP = 0.25
HINDI_EM = 0.26
ARROW_H = 0.38
PAD = 0.18                 # board edge to arrow column / km
ARROW_COL = 0.52
ENTRY_H = 0.67             # bilingual entry: Hindi (ink 0.27 above its baseline) over Latin (cap 0.25 + 0.06 descender), the baselines 0.34 apart
ENTRY_GAP = 0.14
HI_TOP = 0.27
LAT_BELOW_HI = 0.34
TOP = 0.20


def dir_heights(n, bilingual):
    if bilingual: return {1: 1.45, 2: 1.90, 3: 2.70}[n]
    return {1: 1.05, 2: 1.30, 3: 1.90}[n]


def layout_dir(kit, lines, bilingual=False, min_w=0.0):
    """lines: [{name, km, arrow, hi}]; hi = key of a Hindi word mesh or None. Returns a record or None."""
    n = len(lines)
    if n < 1 or n > 3: return None
    names = [kit.clean(l['name']) for l in lines]
    if not all(names): return None
    bilingual = bool(bilingual) and any(l.get('hi') and kit.word(l['hi']) for l in lines)
    h = dir_heights(n, bilingual)
    cap = DIR_CAP
    while True:
        nm = max(kit.width(t, cap) for t in names)
        if bilingual:
            nm = max(nm, max((kit.word(l['hi'])['ink'][1] - kit.word(l['hi'])['ink'][0]) * HINDI_EM for l in lines if l.get('hi') and kit.word(l['hi'])))
        nu = max(kit.width(str(l['km']), cap) for l in lines)
        km = kit.width('km', cap, 0.62)
        need = PAD + ARROW_COL + nm + 0.32 + nu + 0.06 + km + PAD
        fr = kit.frame_for(next((w for w in kit.widths if w >= max(need, min_w) - 1e-6 and w >= 2.8), None) or 99, h)
        if fr is not None or cap <= 0.2: break
        cap -= 0.01
    if fr is None: return None
    w = fr['w']; bottom = fr['bottom']
    pitch = (h - 0.4 + ENTRY_GAP) / n if bilingual else (h - 0.4) / n
    parts = []
    for k, l in enumerate(lines):
        if bilingual:
            top = (h + ENTRY_H) / 2 if n == 1 else h - TOP - pitch * k                 # top of this entry above the board bottom
            hi_base = bottom + top - HI_TOP; base = hi_base - LAT_BELOW_HI; arrow_v = bottom + top - ENTRY_H / 2
        else:
            vc = bottom + h - 0.20 - pitch * (k + 0.5) if n > 1 else bottom + h / 2
            base = vc - cap / 2; arrow_v = vc
        kit.put_arrow(parts, l['arrow'], ARROW_H, -w / 2 + PAD + ARROW_COL / 2, arrow_v)
        kmw = kit.put_text(parts, 'km', cap, 0.62, w / 2 - PAD, base, 'r')
        numw = kit.put_text(parts, str(l['km']), cap, 1.0, w / 2 - PAD - kmw - 0.06, base, 'r')
        left = -w / 2 + PAD + ARROW_COL
        avail = (w / 2 - PAD - kmw - 0.06 - numw - 0.26) - left
        kit.put_text(parts, names[k], cap, 1.0, left, base, 'l', maxw=avail)
        if bilingual and l.get('hi') and kit.word(l['hi']):
            kit.put_word(parts, l['hi'], HINDI_EM, left, hi_base, 'l', maxw=avail + numw + 0.26)
    return dict(type='dir', frame=fr['mesh'], w=w, h=h, bottom=bottom, cap=round(cap, 3), bilingual=bilingual, parts=parts,
                lines=['%s %d km' % (names[i], lines[i]['km']) for i in range(n)])


def layout_town(kit, name, alt_m=None, hindi=None, bilingual=False):
    name = kit.clean(name).upper()
    if not name: return None
    bilingual = bool(bilingual) and bool(hindi) and bool(kit.word(hindi))
    h = 1.45 if bilingual else 1.05
    cap = 0.30
    while True:
        need = max(kit.width(name, cap) + 0.9, 2.4)
        if bilingual: need = max(need, (kit.word(hindi)['ink'][1] - kit.word(hindi)['ink'][0]) * HINDI_EM + 0.9)
        fr = kit.frame_for(next((w for w in kit.widths if w >= need - 1e-6), None) or 99, h)
        if fr is not None or cap <= 0.2: break
        cap -= 0.01
    if fr is None: return None
    w = fr['w']; bottom = fr['bottom']
    parts = []
    alt = ('ALT. %d m' % int(round(alt_m))) if alt_m is not None else None
    if bilingual:
        kit.put_text(parts, name, cap, 1.0, 0.0, bottom + h - 0.20 - cap, 'c', maxw=w - 0.6)
        kit.put_word(parts, hindi, HINDI_EM, 0.0, bottom + 0.38, 'c', maxw=w - 0.6)
        if alt: kit.put_text(parts, alt, 0.11, 1.0, 0.0, bottom + 0.12, 'c')
    elif alt:
        kit.put_text(parts, name, cap, 1.0, 0.0, bottom + h - 0.20 - cap - 0.06, 'c', maxw=w - 0.6)
        kit.put_text(parts, alt, 0.12, 1.0, 0.0, bottom + 0.19, 'c')
    else:
        kit.put_text(parts, name, cap, 1.0, 0.0, bottom + h / 2 - cap / 2, 'c', maxw=w - 0.6)
    return dict(type='town', frame=fr['mesh'], w=w, h=h, bottom=bottom, cap=round(cap, 3), bilingual=bilingual, parts=parts, lines=[name] + ([alt] if alt else []))


def layout_route(kit, ref):
    """ref like 'NH 109K' / 'SH 40'."""
    fam, num = ref.split(' ', 1)
    cap = 0.19
    need = kit.width(num, cap) / 0.72
    sh = None
    for s in sorted([s for s in kit.shields if s['family'] == fam], key=lambda s: s['w']):
        if s['w'] >= need - 1e-6: sh = s; break
    if sh is None:
        sh = sorted([s for s in kit.shields if s['family'] == fam], key=lambda s: -s['w'])[0]
    w, h, bottom = sh['w'], sh['h'], sh['bottom']
    black = fam == 'NH'
    parts = []
    kit.put_text(parts, fam, 0.115, 1.0, 0.0, bottom + h * 0.66, 'c', black=black)
    kit.put_text(parts, num, cap, 1.0, 0.0, bottom + h * 0.34, 'c', black=black, maxw=w * 0.72)
    return dict(type='route', frame=sh['mesh'], w=w, h=h, bottom=bottom, cap=cap, bilingual=False, parts=parts, lines=[ref])


# ================================================================================ world transforms
def instances(rec, x, y, z, yaw_deg, off=0.129, ndigits=3):
    """[(mesh, [x, y, z, yaw, sx, sy, sz])] in game metres / degrees for one placed record (frame + parts)."""
    th = math.radians(yaw_deg)
    c, s = math.cos(th), math.sin(th)
    out = [(rec['frame'], [round(x, ndigits), round(y, ndigits), round(z, ndigits), round(yaw_deg, 2), 1.0, 1.0, 1.0])]
    for p in rec['parts']:
        wx = x + off * c + p['u'] * s
        wy = y + off * s - p['u'] * c
        wz = z + p['v']
        out.append((p['mesh'], [round(wx, ndigits), round(wy, ndigits), round(wz, ndigits), round(yaw_deg, 2), p['s'], p['s'], p['s']]))
    return out
