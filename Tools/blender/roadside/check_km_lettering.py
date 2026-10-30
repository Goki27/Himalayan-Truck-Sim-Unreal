"""Tests of the km-stone lettering (IRC:8-1980 cl.5-7), Blender headless:
  blender -b --factory-startup --python-exit-code 1 --python check_km_lettering.py
Checks on the SAMPLE list: both broad faces lettered (route on the dome, place + distance on the body), the chainage stacked on the road-side edge,
IRC:8 margins (50 mm sides and top, 75 mm bottom), text heights not above IRC (80 / 100 / 130 mm), Hindi on km 1-4 of 5 and Roman on every 5th,
Roman fallback (reported) when a Hindi outline is missing, white letters on the green SH dome."""
import bpy, os, sys, json
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
import make_env_gap_kit as K
R = []


def check(name, ok, detail=''):
    R.append(bool(ok)); print(('PASS  ' if ok else 'FAIL  ') + name + (('   ' + str(detail)) if detail != '' else ''))


def faces(me, slot, pred):
    return [p for p in me.polygons if me.materials[p.material_index].name == slot and pred(p.center)]


def verts_of(me, polys): return [me.vertices[i].co for p in polys for i in p.vertices]


def run():
    # HTS_KM_LIST = a placed set (km_stones.json of the roadside stage): the per-stone IRC:8 checks on every stone of it, not the SAMPLE-only ones
    lst = os.environ.get('HTS_KM_LIST')
    rows = K.build_km_set(lst or os.path.join(HERE, 'km_stones_SAMPLE.json'), None, export=False)
    by = {r['id']: r for r in rows}
    check('one mesh per stone', len(rows) == (len(json.load(open(lst, encoding='utf-8'))['stones']) if lst else 3), len(rows))
    for r in rows:
        me = bpy.data.meshes.get(r['mesh']); g = r['geom']
        check('mesh exists ' + r['id'], me is not None)
        if me is None: continue
        dome_slot = 'M_HTS_Sign_White' if r['cls'] == 'SH' else 'M_HTS_Sign_Black'
        for side, sx in (('back face (-X)', -1), ('front face (+X)', 1)):
            on = lambda c, sx=sx: (c.x * sx) > g['ht'] - 1e-4
            body_ink = verts_of(me, faces(me, 'M_HTS_Sign_Black', lambda c: on(c) and c.z < g['z_body_top']))
            dome_ink = verts_of(me, faces(me, dome_slot, lambda c: on(c) and c.z > g['z_body_top']))
            check('body lettered ' + side + ' ' + r['id'], len(body_ink) > 20, len(body_ink))
            check('route on the dome ' + side + ' ' + r['id'], g['flat'] or len(dome_ink) > 10, len(dome_ink))
            if body_ink:
                ys = [v.y for v in body_ink]; zs = [v.z for v in body_ink]
                check('side margins 50 mm ' + side + ' ' + r['id'], max(abs(min(ys)), abs(max(ys))) <= g['hw'] - 0.05 + 1e-3, round(max(abs(min(ys)), abs(max(ys))), 3))
                check('top margin 50 / bottom 75 mm ' + side + ' ' + r['id'], min(zs) >= g['z_plinth'] + 0.075 - 1e-3 and max(zs) <= g['z_body_top'] - 0.05 + 1e-3, (round(min(zs), 3), round(max(zs), 3)))
        edge = verts_of(me, faces(me, 'M_HTS_Sign_Black', lambda c: c.y < -g['hw'] + 1e-4))
        check('chainage on the road-side edge ' + r['id'], len(edge) > 10, len(edge))
        check('no n-gons ' + r['id'], max(len(pg.vertices) for pg in me.polygons) <= 4, max(len(pg.vertices) for pg in me.polygons))
        if edge:
            zs = sorted(v.z for v in edge)
            check('chainage stacked (taller than wide) ' + r['id'], (zs[-1] - zs[0]) > (max(v.x for v in edge) - min(v.x for v in edge)), r['sizes'].get('chain'))
            # IRC:8 cl.6: the place name 80 mm. For Devanagari read as the full height of the line, matras included (the Ranikhet-1 photo: the name fills the face):
            # measured on the ink itself, it must reach 75 mm where the width allows it (ALMORA / RANIKHET do: ink 1.24 / 1.08 em high, 3.4 em wide)
            if r['script'] == 'hi' and body_ink:
                z_split = g['z_plinth'] + 0.075 + r['sizes']['dist'] + 0.02
                up = [v.z for v in body_ink if v.z > z_split]
                hgt = (max(up) - min(up)) if up else 0.0
                check('Hindi place name 75-81 mm high (IRC:8 80 mm) ' + r['id'], 0.075 <= hgt <= 0.081, round(hgt, 4))
        for k, lim in (('place', 0.080), ('dist', 0.130), ('route', 0.100), ('chain', 0.130)):
            if k in r['sizes']: check('%s height <= IRC %d mm %s' % (k, lim * 1000, r['id']), r['sizes'][k] <= lim + 1e-6, r['sizes'][k])
    if lst:
        # the placed set: the script cycle (Roman every 5th km, Hindi between unless an outline is missing) and the 5th-km stone on every km divisible by 5
        kmof = {s['id']: s['km'] for s in json.load(open(lst, encoding='utf-8'))['stones']}
        for r in rows:
            fifth = kmof[r['id']] % 5 == 0
            check('script cycle ' + r['id'], r['script'] == 'latin' if fifth else r['script'] in ('hi', 'latin'), r['script'])
        return
    check('km 12 in Hindi (IRC:8 script cycle)', by['SAMPLE_K12']['script'] == 'hi', by['SAMPLE_K12']['script'])
    check('km 15 (5th) in Roman', by['SAMPLE_K15']['script'] == 'latin', by['SAMPLE_K15']['script'])
    check('km 15 uses the 5th-km stone', by['SAMPLE_K15']['base'] == 'NH_5th')
    check('missing Hindi outline -> Roman fallback, reported', by['SAMPLE_K108']['script'] == 'latin' and by['SAMPLE_K108'].get('fallback'), by['SAMPLE_K108'].get('fallback'))
    # break: bad rows are refused with a reason, not built half
    bad = os.path.join(K.tempfile.gettempdir(), 'km_bad.json')
    json.dump({'stones': [{'id': 'B1', 'cls': 'XX', 'route': 'NH 1', 'km': 3, 'fwd': {'place': 'A', 'km': 1}, 'back': {'place': 'B', 'km': 2}},
                          {'id': 'B2', 'cls': 'NH', 'route': 'NH 1', 'km': -4, 'fwd': {'place': 'A', 'km': 1}, 'back': {'place': 'B', 'km': 2}},
                          {'id': 'B3', 'cls': 'NH', 'route': 'NH 1', 'km': 7, 'fwd': {'place': '', 'km': 1}, 'back': {'place': 'B', 'km': 2}}]}, open(bad, 'w'))
    try:
        K.build_km_set(bad, None, export=False); check('bad rows refused', False, 'built')
    except ValueError as ex:
        msg = str(ex); check('bad rows refused with every reason', all(s in msg for s in ('B1', 'B2', 'B3')), msg[:160])
    # a very long name still fits (shrinks, never overflows the face)
    long_ = os.path.join(K.tempfile.gettempdir(), 'km_long.json')
    json.dump({'stones': [{'id': 'L1', 'cls': 'NH', 'route': 'NH 109K', 'km': 135, 'fwd': {'place': 'PITHORAGARH CANTONMENT', 'km': 1234}, 'back': {'place': 'X', 'km': 0}}]}, open(long_, 'w'))
    r = K.build_km_set(long_, None, export=False)[0]; me = bpy.data.meshes.get(r['mesh'])
    ink = verts_of(me, faces(me, 'M_HTS_Sign_Black', lambda c: abs(c.x) > r['geom']['ht'] - 1e-4 and c.z < r['geom']['z_body_top']))
    check('long name stays inside the side margins', max(abs(v.y) for v in ink) <= r['geom']['hw'] - 0.05 + 1e-3, round(max(abs(v.y) for v in ink), 3))
    # IRC:8 cl.5.2: a long place name keeps its 80 mm height; its letters get thinner and closer instead
    g = r['geom']; z_split = g['z_plinth'] + 0.075 + r['sizes']['dist'] + 0.02
    up = [v.z for v in ink if v.x < 0 and v.z > z_split]                       # the long name is on the -X face (fwd)
    hgt = (max(up) - min(up)) if up else 0.0
    check('long name keeps the 80 mm height (IRC:8 cl.5.2)', hgt >= 0.078, round(hgt, 4))


if __name__ == '__main__':
    try: run()
    except Exception as ex:
        import traceback; traceback.print_exc(); check('runs without error', False, repr(ex))
    print('RESULT %d passed, %d failed' % (sum(R), len(R) - sum(R)))
    sys.exit(0 if all(R) else 1)
