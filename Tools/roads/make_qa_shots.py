"""Builds a shot list (for Tools/shots.py) that visits every kind of place on the road network where an artifact could hide: big and small
junctions, hairpins of every class, bridges of every kind, both ends of the tunnels, dead-end bulbs, joints, landmarks, and the worst
patches the mesh audit found. Two views per place (oblique and from above). Usage:
  python -I Tools/roads/make_qa_shots.py OUT.json [--per N]
then: python Tools/shots.py OUT.json <out_dir>"""
import json, math, os, random, sys
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE); sys.path.insert(0, os.path.join(HERE, '..', 'kumaon'))
import geo
GEN = os.path.join(geo.ROOT, 'Data', 'Generated')


def length(r):
    return float(np.hypot(*np.diff(np.asarray(r['pts'])[:, :2], axis=0).T).sum())


def main():
    out = sys.argv[1]
    per = int(sys.argv[sys.argv.index('--per') + 1]) if '--per' in sys.argv else 2
    d = json.load(open(os.path.join(GEN, 'kumaon_roads.json')))
    R = d['roads']; J = d['junctions']
    rnd = random.Random(7)
    places = []                                                    # (name, x, y, yaw_deg looking direction, height)
    def add(name, x, y, yaw=90.0, h=45.0): places.append((name, float(x), float(y), float(yaw), float(h)))
    for j in sorted(J, key=lambda j: -j['n'])[:per]: add('junction_big', j['x'], j['y'], 90, 60)
    for j in rnd.sample([j for j in J if j['n'] == 3 and j['cls'] <= 2], min(per, 3)): add('junction_T', j['x'], j['y'], 0, 40)
    for j in rnd.sample([j for j in J if j['n'] == 4], min(per, 3)): add('junction_X', j['x'], j['y'], 180, 40)
    hp = json.load(open(os.path.join(GEN, 'hairpin_candidates.json')))
    for cls in (0, 1, 3, 4):
        for h in [h for h in hp if h['cls'] == cls][:per]: add('hairpin_class%d' % cls, h['x'], h['y'], rnd.choice([0, 90, 180, 270]), 50)
    for kind in ('tunnel', 'viaduct', 'river', 'osm'):
        rs = sorted([r for r in R if r.get('structure') == kind and length(r) > 15], key=lambda r: -length(r))[:per]
        for r in rs:
            p = np.asarray(r['pts'])
            if kind == 'tunnel':
                for end, other in ((p[0], p[min(3, len(p) - 1)]), (p[-1], p[max(len(p) - 4, 0)])):
                    v = other[:2] - end[:2]; yaw = math.degrees(math.atan2(-v[1], -v[0]))        # look from outside into the portal
                    add('tunnel_portal', end[0] + v[0] / max(np.hypot(*v), 1e-6) * -25, end[1] + v[1] / max(np.hypot(*v), 1e-6) * -25, yaw, 14)
            else:
                m = p[len(p) // 2]; t = p[min(len(p) - 1, len(p) // 2 + 2)] - p[max(0, len(p) // 2 - 2)]
                yaw = math.degrees(math.atan2(t[0], -t[1]))                                       # across the road
                add('bridge_' + kind, m[0], m[1], yaw, 35)
    ends = []
    for r in R:
        if length(r) > 80 and not r.get('structure'):
            for side in (0, 1):
                ends.append((r, side))
    # dead ends: road ends that are neither arms nor joints are found by the audit; here take long roads' ends from the audit file if present
    audit = os.path.join(GEN, 'audit_mesh.json')
    if os.path.exists(audit):
        a = json.load(open(audit))
        blobs = a['blobs'] if isinstance(a, dict) else a
        for kind in ('buried', 'floating'):
            for b in sorted([b for b in blobs if b['kind'] == kind and not b.get('span')], key=lambda b: -abs(b['worst']) * min(b['n'], 60))[:per + 1]:
                add('patch_' + kind, b['x'], b['y'], rnd.choice([0, 90, 180, 270]), 40)
        net = a.get('network', {}) if isinstance(a, dict) else {}
        for s in net.get('joint_steps', [])[:per]: add('joint_step', s[1], s[2], 90, 30)
        for s in net.get('loose', [])[:per]: add('loose_end', s[1], s[2], 90, 30)
    lm = os.path.join(GEN, 'landmark_placements.json')
    if os.path.exists(lm):
        for m in json.load(open(lm))[:2]: add('landmark', m['x'], m['y'], 90, 50)
    shots = []
    for i, (name, x, y, yaw, h) in enumerate(places):
        back = h / math.tan(math.radians(40))
        cx = x - math.cos(math.radians(yaw)) * back; cy = y - math.sin(math.radians(yaw)) * back
        shots.append(dict(name='%02d_%s_obl' % (i, name), cam=[round(cx, 1), round(cy, 1), h], target=[round(x, 1), round(y, 1), 0]))
        shots.append(dict(name='%02d_%s_top' % (i, name), cam=[round(x, 1), round(y, 1), h * 1.5], target=[round(x, 1), round(y + 3, 1), 0]))
    json.dump(shots, open(out, 'w'), indent=1)
    print(len(places), 'places,', len(shots), 'shots ->', out)


if __name__ == '__main__':
    main()
