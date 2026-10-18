"""Step 2c of the Kumaon map build: junctions.

OSM junction clusters (slip roads, short links, dual-carriageway ends) collapse into a few metres at 1:19 and the road
ribbons pile up on each other. Here:
  - only points where 3+ roads meet are junctions (a class change between two roads is just a joint, no pad),
  - junctions closer than MERGE_M are merged into one pad at the cluster centre (radius covers the cluster),
  - every road is trimmed back to the edge of the pad it touches (the pad mesh paves the middle), and its end height
    is eased onto the pad height over the last 20 m.
Reads Data/Generated/kumaon_roads_raw.json (build_roads.py + route_roads.py), writes kumaon_roads.json (carve.py and
the editor read that). Usage: python -I finalize_roads.py
"""
import json, os, sys
import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import geo

OUT = os.path.join(geo.ROOT, 'Data', 'Generated')
MERGE_M = 25.0
SHOULDER_M = 1.5


def main():
    data = json.load(open(os.path.join(OUT, 'kumaon_roads_raw.json')))
    roads = data['roads']
    ends = {}
    for ri, r in enumerate(roads):
        for side, key in ((0, tuple(r['a'])), (1, tuple(r['b']))):
            ends.setdefault(key, []).append((ri, side))
    nodes = [k for k, v in ends.items() if len(v) >= 3]
    pos = {k: np.mean([roads[ri]['pts'][0 if side == 0 else -1][:3] for ri, side in ends[k]], axis=0) for k in nodes}
    # greedy bounded clustering: a node joins a cluster only if it lies within MERGE_M of that cluster's centre
    # (no chaining: a town's street grid must not become one giant pad)
    order = sorted(nodes, key=lambda k: -len(ends[k]))
    centres, members_of = [], []
    for k in order:
        best, bd = -1, MERGE_M
        for ci, c in enumerate(centres):
            d = float(np.hypot(*(pos[k][:2] - c[:2])))
            if d < bd: best, bd = ci, d
        if best < 0:
            centres.append(pos[k].copy()); members_of.append([k])
        else:
            members_of[best].append(k)
            centres[best] = np.mean([pos[m] for m in members_of[best]], axis=0)
    clusters = {i: m for i, m in enumerate(members_of)}

    junctions = []
    trims = {}     # (road index, side) -> (centre xy, radius, z)
    for members in clusters.values():
        P = np.array([pos[k] for k in members])
        c = P.mean(axis=0)
        touching = [(ri, side) for k in members for ri, side in ends[k]]
        wmax = max(roads[ri]['width'] for ri, _ in touching)
        spread = float(np.max(np.hypot(P[:, 0] - c[0], P[:, 1] - c[1]))) if len(P) > 1 else 0.0
        radius = min(wmax * 0.5 + spread + 1.0, wmax * 0.5 + 12.0)
        junctions.append(dict(x=round(float(c[0]), 2), y=round(float(c[1]), 2), z=round(float(c[2]), 2),
                              r=round(radius, 2), n=len(touching)))
        for ri, side in touching: trims[(ri, side)] = (c, radius)
    # roads entirely inside one pad (tiny links) disappear; others are trimmed at the pad edge
    out_roads, dropped = [], 0
    for ri, r in enumerate(roads):
        p = np.asarray(r['pts'], np.float64)
        keep = np.ones(len(p), bool)
        for side in (0, 1):
            t = trims.get((ri, side))
            if t is None: continue
            c, rad = t
            d = np.hypot(p[:, 0] - c[0], p[:, 1] - c[1])
            inside = d < rad - 0.5
            # trim only the run of points from this end that is inside the pad
            idx = range(len(p)) if side == 0 else range(len(p) - 1, -1, -1)
            for i in idx:
                if inside[i]: keep[i] = False
                else: break
            # ease the end height onto the pad over 20 m
            kept = np.where(keep)[0]
            if len(kept) == 0: break
            e = kept[0] if side == 0 else kept[-1]
            for j in range(len(p)):
                dist = np.hypot(p[j, 0] - p[e, 0], p[j, 1] - p[e, 1])
                if dist < 20.0 and keep[j]:
                    w = 1.0 - dist / 20.0
                    p[j, 2] = p[j, 2] * (1 - w) + c[2] * w
        q = p[keep]
        if len(q) < 2: dropped += 1; continue
        r2 = dict(r); r2['pts'] = [[round(float(x), 2), round(float(y), 2), round(float(z), 2)] for x, y, z in q]
        out_roads.append(r2)
    data2 = dict(data); data2['roads'] = out_roads; data2['junctions'] = junctions
    json.dump(data2, open(os.path.join(OUT, 'kumaon_roads.json'), 'w'))
    print(f'{len(nodes)} junction points -> {len(junctions)} pads (merged within {MERGE_M:.0f} m); '
          f'{len(out_roads)} roads kept, {dropped} links swallowed by pads')


if __name__ == '__main__':
    main()
