"""Result block and table of the region gantries, written from gantry_manifest.json / gantry_instances.json / gantry_report.json (so the numbers in the documentation are never typed by hand).
    python -I -X utf8 Tools/roads/gantry_table.py --region uttarakhand [--tag uk17 --check]        prints the two blocks (--check: runs the checker too, its TOTAL line and measured ranges go into the result block)
    python -I -X utf8 Tools/roads/gantry_table.py --region uttarakhand --doc Docs/ROAD_SIGNS_GANTRY.md      replaces the text between the marker pairs of the document:
        <!-- GANTRY_RESULT_START --> ... <!-- GANTRY_RESULT_END -->      the numbers of the last run
        <!-- GANTRY_TABLE_START --> ... <!-- GANTRY_TABLE_END -->        one row per gantry
Run it after every Tools/roads/gen_gantries.py run (and after the checker has printed 0 violations)."""
import argparse, collections, json, math, os, re, subprocess, sys, time
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import signlayout as lay

ROOT = os.path.abspath(os.path.join(HERE, '..', '..'))


def run_checker(region, tag):
    """Runs verify_gantry_instances.py; returns (TOTAL line, the two lines of measured ranges, exit code)."""
    cmd = [sys.executable, '-I', '-X', 'utf8', os.path.join(HERE, 'verify_gantry_instances.py'), '--region', region] + (['--tag', tag] if tag else [])
    r = subprocess.run(cmd, capture_output=True, text=True, encoding='utf-8')
    lines = r.stdout.splitlines()
    total = next((l for l in reversed(lines) if l.startswith('TOTAL')), 'TOTAL: (no result)')
    meas = [l.strip() for l in lines if l.startswith('  smallest leg') or l.startswith('  turn over')]
    return total, meas, r.returncode


def blocks(region, kit_dir, gantry_kit_dir, check_tag=None, check=False):
    base = os.path.join(ROOT, 'Data', 'Regions', region)
    man = json.load(open(os.path.join(base, 'gantry_manifest.json'), encoding='utf-8'))
    inst = json.load(open(os.path.join(base, 'gantry_instances.json'), encoding='utf-8'))
    rep = json.load(open(os.path.join(base, 'gantry_report.json'), encoding='utf-8'))
    G = man['gantries']
    kit = lay.Kit(kit_dir)
    tri = {}
    for ch, g in kit.glyphs.items():
        tri[g['mesh']] = g.get('tris', 0)
        if 'mesh_black' in g: tri[g['mesh_black']] = g.get('tris', 0)
    for v in kit.arrows.values(): tri[v['mesh']] = v.get('tris', 0)
    for p in kit.plates: tri[p['mesh']] = p.get('tris', 0)
    for w in kit.words.values(): tri[w['mesh']] = w.get('tris', 0)
    gk = json.load(open(os.path.join(gantry_kit_dir, 'gantry_kit_manifest.json'), encoding='utf-8'))
    for m, v in gk['meshes'].items(): tri[m] = v['tris']
    per_t = []; per_n = []
    for g in G:
        t = n = 0
        for m, rows in inst.items():
            for r in rows:
                if math.hypot(r[0] - g['x'], r[1] - g['y']) <= g['span'] / 2 + 3.0: t += tri.get(m, 0); n += 1
        per_t.append(t); per_n.append(n)
    lines = [d for g in G for d in g['dests']]
    structure = sum(len(r) for m, r in inst.items() if m.startswith('SM_HTS_Gantry'))
    plates = sum(len(r) for m, r in inst.items() if m.startswith('SM_HTS_SignKit_Plate_'))
    n_inst = sum(len(r) for r in inst.values())
    cities = collections.Counter(g['city'] for g in G)
    spans = collections.Counter(g['span'] for g in G)
    refs = collections.Counter(g['ref'].split()[0] for g in G)
    boards = collections.Counter(len(g['boards']) for g in G)
    no_hi = sorted({d['name'] for d in lines if not d.get('hi')})
    st = rep.get('stats', {})
    block_reasons = sorted(((v, k[len('no spot: '):]) for k, v in st.items() if k.startswith('no spot: ')), reverse=True)[:4]
    run = os.path.basename(os.path.dirname(man.get('net') or '')) or '?'
    sg = (rep.get('inputs') or {}).get('signs') or {}
    res = []
    res.append('**Last run:** road run `%s` (`%s`), generator run %s%s.' % (run, man.get('net', '?').replace('\\', '/').split('HimalayanTruckSim_UE/')[-1], man.get('generated', '?'),
                                                                       (', roadside signs of %s (%d signs)' % (sg.get('generated'), sg.get('n'))) if sg else ''))
    res.append('- **%d gantries in %d cities** (%s); %s; %d on dual roads; spans %s.' % (len(G), len(cities), ', '.join('%s %d' % (c, n) for c, n in cities.most_common()),
                                                                                    ' and '.join('%d on %s' % (n, r) for r, n in sorted(refs.items())), sum(1 for g in G if g['dual']),
                                                                                    ', '.join('%g m x%d' % (s, n) for s, n in sorted(spans.items()))))
    res.append('- %d board lines (%d with a Hindi word), %d plates (%s); names without a Hindi word: %s.' % (len(lines), sum(1 for d in lines if d.get('hi')), plates,
                                                                                                       ', '.join('%d gantries with %d board%s' % (n, k, '' if k == 1 else 's') for k, n in sorted(boards.items(), reverse=True)), ', '.join(no_hi) or 'none'))
    res.append('- `gantry_instances.json`: %d instances of %d meshes (%d structure, %d plates, %d letters / arrows / Hindi words); %d - %d triangles per gantry (mean %d), %d - %d instances (mean %d).'
               % (n_inst, len(inst), structure, plates, n_inst - structure - plates, min(per_t), max(per_t), round(sum(per_t) / len(per_t)), min(per_n), max(per_n), round(sum(per_n) / len(per_n))))
    res.append('- %d gantries repeat the lines of the roadside board of the same approach (`repeats` in the manifest); km numbers on the boards: %d - %d.'
               % (sum(1 for g in G if g.get('repeats')), min(d['km'] for d in lines), max(d['km'] for d in lines)))
    res.append('- Selection: %s approaches considered, %s near a city with a plan, %s with a valid spot; the main reasons for no spot: %s.'
               % (st.get('approaches considered', '?'), st.get('approaches considered', 0) - st.get('no plan', 0) if st else '?', rep.get('candidates_with_spot', '?'), '; '.join('%s %d' % (k, v) for v, k in block_reasons)))
    if check:
        total, meas, rc = run_checker(region, check_tag)
        res.append('- **Checker** (`verify_gantry_instances.py`, run %s): `%s`. Measured:' % (time.strftime('%Y-%m-%d %H:%M'), total))
        res.append('')
        res.append('```')
        res.extend(meas)
        res.append('```')
    tab = ['| id | city | J | road | span | before | lines (name km arrow) |', '|---|---|---|---|---|---|---|']
    for g in G:
        tab.append('| %s | %s | %d | %s%s | %g | %g | %s |' % (g['id'], g['city'], g['junction'], g['ref'], ' dual' if g['dual'] else '', g['span'], g['before_m'], ', '.join('%s %d %s' % (d['name'], d['km'], d['arrow']) for d in g['dests'])))
    return '\n'.join(res), '\n'.join(tab)


def replace_block(text, tag, body):
    pat = re.compile(r'(<!-- %s_START -->\n).*?(\n<!-- %s_END -->)' % (tag, tag), re.S)
    if not pat.search(text): raise SystemExit('markers %s_START / %s_END not found in the document' % (tag, tag))
    return pat.sub(lambda m: m.group(1) + body + m.group(2), text, count=1)


def main(argv):
    ap = argparse.ArgumentParser()
    ap.add_argument('--region', default='uttarakhand'); ap.add_argument('--doc', default=None)
    ap.add_argument('--tag', default=None, help='road run for the checker (--check)'); ap.add_argument('--check', action='store_true', help='run verify_gantry_instances.py and put its TOTAL line and the measured ranges into the result block')
    ap.add_argument('--kit', default=os.path.join(ROOT, 'Data', 'Furniture', 'SignKit')); ap.add_argument('--gantry-kit', default=os.path.join(ROOT, 'Data', 'Furniture', 'GantryKit'))
    a = ap.parse_args(argv)
    res, tab = blocks(a.region, a.kit, a.gantry_kit, a.tag, a.check)
    if not a.doc:
        print(res); print(); print(tab); return 0
    text = open(a.doc, encoding='utf-8', newline='').read()
    nl = '\r\n' if '\r\n' in text else '\n'
    text = text.replace('\r\n', '\n')
    text = replace_block(text, 'GANTRY_RESULT', res)
    text = replace_block(text, 'GANTRY_TABLE', tab)
    open(a.doc, 'w', encoding='utf-8', newline='').write(text.replace('\n', nl))
    print('document updated: %s (%d gantries)' % (a.doc, len(tab.splitlines()) - 2))
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
