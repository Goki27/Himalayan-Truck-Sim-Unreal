"""Unit tests of bridge_params (pure Python: runs in Blender's Python or any Python 3):
  python check_bridge_params.py        (or blender -b --factory-startup --python-exit-code 1 --python check_bridge_params.py)
Checks the validator refuses hostile parameter files loudly and that derive() gives the code-based numbers."""
import json, math, os, sys
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
import bridge_params as BP

R = []


def check(name, ok, detail=''):
    R.append(bool(ok)); print(('PASS  ' if ok else 'FAIL  ') + name + (('   ' + str(detail)) if detail != '' else ''))


def base(**kw):
    p = dict(schema='hts_bridge/1', id='t', type='rcc_girder', spans_m=[20.0, 20.0], deck_width_m=8.5, carriageway_m=7.5, deck_top_above_bed_m=8.0,
             skew_deg=0.0, gradient=0.0, railing='crash_barrier_rcc', pier=dict(type='wall'), abutment=dict(type='rcc_wall'), age=dict(year=2000, weathering=0.3))
    p.update(kw); return p


def refused(p, word):
    e = BP.validate(p)
    return any(word in x for x in e), e


# ---- a good file passes
e = BP.validate(base()); check('good rcc_girder file accepted', e == [], e)

# ---- hostile values (the break list of the brief + more)
for name, p, word in [
        ('zero span', base(spans_m=[0.0]), 'span'),
        ('negative span', base(spans_m=[-5.0]), 'span'),
        ('500 m RCC girder span', base(spans_m=[500.0]), 'span'),
        ('no spans', base(spans_m=[]), 'span'),
        ('spans not a list', base(spans_m=20), 'span'),
        ('NaN span', base(spans_m=[float('nan')]), 'span'),
        ('inf height', base(deck_top_above_bed_m=float('inf')), 'height'),
        ('negative height', base(deck_top_above_bed_m=-3.0), 'height'),
        ('height below clearance', base(deck_top_above_bed_m=0.5), 'height'),
        ('deck narrower than carriageway', base(deck_width_m=6.0), 'width'),
        ('carriageway 1 m', base(carriageway_m=1.0, deck_width_m=2.0), 'width'),
        ('skew 80 deg', base(skew_deg=80.0), 'skew'),
        ('gradient 40 %', base(gradient=0.40), 'gradient'),
        ('unknown type', base(type='rope_of_spaghetti'), 'type'),
        ('unknown railing', base(railing='laser'), 'railing'),
        ('unknown pier', base(pier=dict(type='balloon')), 'pier'),
        ('10000 spans', base(spans_m=[20.0] * 10000), 'span'),
        ('weathering 7', base(age=dict(year=2000, weathering=7)), 'weathering'),
        ('wrong schema', base(schema='other/9'), 'schema'),
        ('string number', base(deck_width_m='8.5'), 'width'),
        ('bool number', base(deck_top_above_bed_m=True), 'height'),
]:
    ok, e = refused(p, word); check('refused: ' + name, ok, e[:2])

# ---- per-type span limits
ARCH = dict(type='masonry_arch', spans_m=[30.8], pier=dict(type='none'), abutment=dict(type='masonry'), railing='masonry_parapet', length_m=39.94)
e = BP.validate(base(deck_top_above_bed_m=12.0, arch=dict(rise_m=7.7, ring_depth_m=1.2, shape='segmental'), **ARCH))
check('masonry arch 30.8 m, rise 7.7, 12 m high accepted', e == [], e)
ok, e = refused(base(deck_top_above_bed_m=5.9, arch=dict(rise_m=7.7, ring_depth_m=1.2, shape='segmental'), **ARCH), 'does not fit')
check('arch taller than the deck height refused (rise + ring + cushion > height)', ok, e[:1])
ok, e = refused(base(deck_top_above_bed_m=12.0, arch=dict(rise_m=7.7, ring_depth_m=1.2, shape='segmental'), **dict(ARCH, length_m=31.0)), 'abutment')
check('arch length leaving no abutment refused', ok, e[:1])
d = BP.derive(base(deck_top_above_bed_m=12.0, arch=dict(rise_m=7.7, shape='segmental'), **ARCH))
check('arch derive: radius from span and rise', abs(d['radius_m'] - (30.8 ** 2 / 4 + 7.7 ** 2) / (2 * 7.7)) < 1e-9, d['radius_m'])
check('arch derive: ring from SP:13 sqrt(R) rule when not given', abs(d['ring_m'] - 0.535 * math.sqrt(d['radius_m'] / 3.75)) < 0.001, d['ring_m'])
check('arch derive: abutments share the OSM length', abs(d['abut_len_m'] - (39.94 - 30.8) / 2) < 1e-9, d['abut_len_m'])
ok, e = refused(base(type='masonry_arch', spans_m=[30.8], railing='masonry_parapet', pier=dict(type='none'), abutment=dict(type='masonry'), arch=dict(rise_m=40.0, ring_depth_m=0.9, shape='segmental')), 'rise')
check('arch rise above half span refused', ok, e[:1])
ok, e = refused(base(type='masonry_arch', spans_m=[30.8], railing='masonry_parapet', pier=dict(type='none'), abutment=dict(type='masonry'), arch=dict(rise_m=-1.0, ring_depth_m=0.9, shape='segmental')), 'rise')
check('negative arch rise refused', ok, e[:1])
ok, e = refused(base(type='jhula', spans_m=[1500.0], deck_width_m=1.2, carriageway_m=1.0, railing='cable', pier=dict(type='none'), abutment=dict(type='anchor'),
                     jhula=dict(sag_ratio=0.09, tower_h_m=6.0)), 'span')
check('1.5 km jhula refused', ok, e[:1])
ok, e = refused(base(type='jhula', spans_m=[100.0], deck_width_m=1.2, carriageway_m=1.0, railing='cable', pier=dict(type='none'), abutment=dict(type='anchor'),
                     jhula=dict(sag_ratio=0.0, tower_h_m=6.0)), 'sag')
check('jhula with zero sag refused (a cable cannot be straight)', ok, e[:1])

# ---- derive(): numbers the assemblers use
d = BP.derive(base())
check('derive: total length = sum of spans', abs(d['length_m'] - 40.0) < 1e-9, d['length_m'])
check('derive: pier stations at span joints', d['pier_x'] == [20.0], d['pier_x'])
check('derive: girder count >= 3 for an 8.5 m deck', d['girders'] >= 3, d['girders'])
check('derive: girders inside the deck', d['girder_y'][0] > -4.25 and d['girder_y'][-1] < 4.25, d['girder_y'])
check('derive: girder depth grows with span', BP.derive(base(spans_m=[24.0]))['girder_depth_m'] > BP.derive(base(spans_m=[12.0]))['girder_depth_m'])
d1 = BP.derive(base(type='rcc_slab', spans_m=[8.0]))
check('derive: rcc_slab has no girders', d1['girders'] == 0, d1['girders'])
d = BP.derive(base(deck_top_above_bed_m=5.9, arch=dict(shape='segmental'), **ARCH))
check('arch without a rise: rise fitted under the deck (rise + ring + cushion = height)', abs(d['rise_m'] + d['ring_m'] + d['cushion_m'] - 5.9) < 0.005 and d['rise_m'] < 30.8 / 4, (d['rise_m'], d['ring_m']))
d = BP.derive(base(deck_top_above_bed_m=20.0, arch=dict(shape='segmental'), **ARCH))
check('arch without a rise, high deck: SP:13 rise span / 4', abs(d['rise_m'] - 30.8 / 4) < 1e-9, d['rise_m'])
ke = BP.validate(json.load(open(BP.KOSI_FILE, encoding='utf-8'))) if os.path.exists(BP.KOSI_FILE) else ['file missing']
check('the kosi example file is valid', ke == [], ke)
check('every DIMS entry has a source tag', all(len(v) == 3 and v[1] in BP.TAGS for v in BP.DIMS.values()), [k for k, v in BP.DIMS.items() if len(v) != 3 or v[1] not in BP.TAGS][:5])
check('schema file parses', 'properties' in json.load(open(BP.SCHEMA_FILE, encoding='utf-8')))

for L, m, want in ((2.83, 2.0, (1, 2)), (40.0, 2.0, (20,)), (2.0, 2.0, (1,)), (0.3, 2.0, (1,)), (5.0, 2.0, (2, 3)), (7.0, 2.0, (3, 4))):
    n = BP.fit_count(L, m); sc = L / (n * m)
    check('fit_count(%.2f, %.0f) = %d, scale %.3f within 1/sqrt2..sqrt2 (or below 1 module)' % (L, m, n, sc), n in want and (L < m or 0.7 <= sc <= 1.415), n)
print('RESULT %d passed, %d failed' % (sum(R), len(R) - sum(R)))
sys.exit(0 if all(R) else 1)
