"""Negative tests of verify_gantry_instances.py: copies of gantry_instances.json / gantry_manifest.json are damaged in one way each (a leg too close to the road, a board too low, a letter outside its board, a Hindi word missing, ...)
and the checker has to find exactly that. The real files are not touched; the damaged copies go to <scratch>/gantry/negative/<name>/.
    python -I -X utf8 Tools/roads/test_verify_gantry_instances.py --region uttarakhand --tag uk16 [--scratch DIR]          exit code 1 if the checker missed one"""
import argparse, contextlib, copy, io, json, math, os, sys
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import verify_gantry_instances as v

ROOT = v.ROOT; WORK = v.WORK


def near(inst, x, y, r):
    return [(m, i) for m, rows in inst.items() for i, row in enumerate(rows) if math.hypot(row[0] - x, row[1] - y) <= r]


def main(argv):
    ap = argparse.ArgumentParser()
    ap.add_argument('--region', default='uttarakhand'); ap.add_argument('--tag', default='uk16'); ap.add_argument('--scratch', default=os.path.join(WORK, 'scratch', 'gantry', 'negative'))
    a = ap.parse_args(argv)
    base = os.path.join(ROOT, 'Data', 'Regions', a.region)
    man0 = json.load(open(os.path.join(base, 'gantry_manifest.json'), encoding='utf-8'))
    inst0 = json.load(open(os.path.join(base, 'gantry_instances.json'), encoding='utf-8'))
    gi = next(i for i, x in enumerate(man0['gantries']) if x['span'] == 24.0)                    # a wide road (span 24 m): the leg_in test needs room to shorten the span
    g = man0['gantries'][gi]; gx, gy = g['x'], g['y']; th = math.radians(g['yaw_deg']); f = (math.cos(th), math.sin(th)); rt = (f[1], -f[0]); half_span = g['span'] / 2

    def own(inst): return near(inst, gx, gy, half_span + 3.0)
    tests = []

    def t_leg_in(man, inst):
        """truss S24 -> S17 and both legs 3.5 m inwards: legs 0.6 m from the road edge"""
        row = inst['SM_HTS_GantryTruss_S24'].pop([i for i, r in enumerate(inst['SM_HTS_GantryTruss_S24']) if math.hypot(r[0] - gx, r[1] - gy) < 0.02][0])
        inst.setdefault('SM_HTS_GantryTruss_S17', []).append(row)
        legs = [i for m, i in own(inst) if m == 'SM_HTS_GantryLeg']
        for i in legs:
            r = inst['SM_HTS_GantryLeg'][i]; s = 1.0 if (r[0] - gx) * rt[0] + (r[1] - gy) * rt[1] > 0 else -1.0
            r[0] = gx + s * rt[0] * 8.5; r[1] = gy + s * rt[1] * 8.5
        g0 = man['gantries'][gi]; g0['span'] = 17.0; g0['truss'] = 'SM_HTS_GantryTruss_S17'
    tests.append(('leg_in', t_leg_in, 'edge3'))

    def t_plate_low(man, inst):
        """the plates (not their letters) 1.2 m lower: boards under 5.5 m"""
        for m, i in own(inst):
            if m.startswith('SM_HTS_SignKit_Plate_'): inst[m][i][2] -= 1.2
    tests.append(('plate_low', t_plate_low, 'clearance'))

    def t_leg_z(man, inst):
        """one leg 0.3 m above the ground"""
        m, i = [x for x in own(inst) if x[0] == 'SM_HTS_GantryLeg'][0]; inst[m][i][2] += 0.3
    tests.append(('leg_z', t_leg_z, 'ground'))

    def t_leg_scale(man, inst):
        """one leg 0.4 longer (scale): the top is above the top chord, the bury differs"""
        m, i = [x for x in own(inst) if x[0] == 'SM_HTS_GantryLeg'][1]; inst[m][i][6] += 0.4
    tests.append(('leg_scale', t_leg_scale, 'ground'))

    def t_letter_out(man, inst):
        """one letter 3 m to the side: outside its board"""
        m, i = [x for x in own(inst) if x[0].startswith('SM_HTS_SignGlyph_LC_')][0]
        inst[m][i][0] += 3.0 * rt[0]; inst[m][i][1] += 3.0 * rt[1]
    tests.append(('letter_out', t_letter_out, 'boards'))

    def t_word_missing(man, inst):
        """one Hindi word removed"""
        m, i = [x for x in own(inst) if x[0].startswith('SM_HTS_SignWord_') or x[0].startswith('SM_HTS_Word')][0]
        inst[m].pop(i)
    tests.append(('word_missing', t_word_missing, 'boards'))

    def t_glyph_swap(man, inst):
        """a letter k becomes an m: the text read back differs from the manifest"""
        m, i = [x for x in own(inst) if x[0] == 'SM_HTS_SignGlyph_LC_k'][0]
        inst['SM_HTS_SignGlyph_LC_m'].append(inst[m].pop(i))
    tests.append(('glyph_swap', t_glyph_swap, 'boards'))

    def t_arrow_swap(man, inst):
        """the arrow of a board points the other way"""
        m, i = [x for x in own(inst) if x[0].startswith('SM_HTS_SignArrow_')][0]
        other = 'SM_HTS_SignArrow_R' if m.endswith('_L') else 'SM_HTS_SignArrow_L'
        inst.setdefault(other, []).append(inst[m].pop(i))
    tests.append(('arrow_swap', t_arrow_swap, 'boards'))

    cache = {}
    netpath = os.path.join(WORK, 'scratch', 'uk_out', a.tag, 'net_prepared.json')

    def t_moved_along(man, inst):
        """the whole gantry (all rows and the manifest) 80 m nearer to its junction ALONG THE ROAD: only about 118 m before it"""
        if 'net' not in cache:
            n_ = v.sl.Net(netpath, None, defer_refs=True); n_.inherit_refs(); n_.bridge_gaps(); cache['net'] = n_
        net = cache['net']; best = None
        for A in [tuple(x) for x in net.J[g['junction']]['arms'] if x[0] == g['approach_road']]:
            ch = v.gc.build_chain(v.sl, net, g['junction'], A, 420.0)
            d = np.hypot(*(ch.P[:, :2] - np.array([gx, gy])[None]).T); i = int(d.argmin())
            if best is None or d[i] < best[0]: best = (d[i], i, ch)
        d0, i, ch = best
        pt = v.gc.chain_pt(ch, float(ch.u[i]) + 80.0)
        dx, dy = float(pt[0] - gx), float(pt[1] - gy)
        for m, i_ in own(inst): inst[m][i_][0] += dx; inst[m][i_][1] += dy
        man['gantries'][gi]['x'] += dx; man['gantries'][gi]['y'] += dy
    tests.append(('moved_along', t_moved_along, 'approach'))

    def t_before_m(man, inst):
        """the manifest says 120 m before the junction, the file puts the gantry 150-260 m before it"""
        man['gantries'][gi]['before_m'] = 120.0
    tests.append(('before_m', t_before_m, 'approach'))

    def t_moved_across(man, inst):
        """the whole gantry 6 m to the side of the road: pivot not on the road"""
        for m, i in own(inst):
            inst[m][i][0] += 6.0 * rt[0]; inst[m][i][1] += 6.0 * rt[1]
        man['gantries'][gi]['x'] += 6.0 * rt[0]; man['gantries'][gi]['y'] += 6.0 * rt[1]
    tests.append(('moved_across', t_moved_across, 'frame'))

    def t_no_fbx(man, inst):
        """a mesh that has no FBX"""
        inst['SM_HTS_NoSuchMesh'] = [[0, 0, 0, 0, 1, 1, 1]]
    tests.append(('no_fbx', t_no_fbx, 'parts'))

    def t_row_dropped(man, inst):
        """the manifest says 2 plates but the file has one: a plate row dropped"""
        m, i = [x for x in own(inst) if x[0].startswith('SM_HTS_SignKit_Plate_')][0]; inst[m].pop(i)
    tests.append(('plate_dropped', t_row_dropped, 'boards'))

    # the undamaged copy has to pass
    tests.insert(0, ('undamaged', lambda man, inst: None, None))
    miss = 0
    for name, fn, kind in tests:
        man = copy.deepcopy(man0); inst = copy.deepcopy(inst0)
        fn(man, inst)
        d = os.path.join(a.scratch, name); os.makedirs(d, exist_ok=True)
        json.dump(man, open(os.path.join(d, 'gantry_manifest.json'), 'w', encoding='utf-8')); json.dump(inst, open(os.path.join(d, 'gantry_instances.json'), 'w'))
        buf = io.StringIO()
        with contextlib.redirect_stdout(buf), contextlib.redirect_stderr(io.StringIO()):
            rc = v.main(['--region', a.region, '--tag', a.tag, '--out', d])
        lines = buf.getvalue().splitlines()
        found = {ln.split()[0]: int(ln.split('violations:')[1].split()[0]) for ln in lines if 'violations:' in ln and ln.startswith('  ')}
        total = int(lines[-1].split()[1])
        ok = (rc == 0 and total == 0) if kind is None else (rc == 1 and found.get(kind, 0) >= 1)
        miss += 0 if ok else 1
        print('%-14s %-5s expected %-10s -> checker: exit %d, %s' % (name, 'OK' if ok else 'MISSED', kind or 'no violation', rc, {k: n for k, n in found.items() if n}))
    print('negative tests: %d of %d detected' % (len(tests) - miss, len(tests)))
    return 1 if miss else 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
