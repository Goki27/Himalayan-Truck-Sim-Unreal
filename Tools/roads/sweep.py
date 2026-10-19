"""Runs a visual sweep plan (Tools/roads/make_sweep.py) against the open editor: for every region it limits the loaded World Partition region to
it (Tools/roads/ue_show_region.py), then captures the region's shots (Tools/shots.py) into <out_dir>/<region>/.
Usage: python Tools/roads/sweep.py PLAN.json OUT_DIR [--only 0,3,5]
Moves the editor's viewport camera (it is the one the person at the editor sees); parks it again at the end."""
import json, os, subprocess, sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..'))
PY = sys.executable


def main():
    plan = json.load(open(sys.argv[1]))
    out = os.path.abspath(sys.argv[2])
    only = {int(x) for x in sys.argv[sys.argv.index('--only') + 1].split(',')} if '--only' in sys.argv else None
    os.makedirs(out, exist_ok=True)
    for i, p in enumerate(plan):
        if only is not None and i not in only: continue
        json.dump(p['region'], open(os.path.join(ROOT, 'Data', 'Generated', 'ue_show_args.json'), 'w'))
        r = subprocess.run([PY, os.path.join(ROOT, 'Tools', 'kumaon', 'ue_run.py'), os.path.join(ROOT, 'Tools', 'roads', 'ue_show_region.py'), '900'], capture_output=True, text=True)
        print('region %d (%.0f, %.0f): %s' % (i, p['region']['cx'], p['region']['cy'], (r.stdout.strip().splitlines() or ['?'])[-1]), flush=True)
        rd = os.path.join(out, 'region_%02d' % i); os.makedirs(rd, exist_ok=True)
        sj = os.path.join(rd, 'shots.json'); json.dump(p['shots'], open(sj, 'w'))
        r = subprocess.run([PY, os.path.join(ROOT, 'Tools', 'shots.py'), sj, rd], capture_output=True, text=True)
        print('  shots:', (r.stdout.strip().splitlines() or ['?'])[-1], flush=True)


if __name__ == '__main__':
    main()
