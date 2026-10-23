"""Exports the driving lanes of a road_graph.json (Docs/ROAD_GRAPH_SCHEMA.md) as a compact binary file for the vehicle core's drive-through harness
(Tests/VehicleCore/tools/LaneDriveMain.cpp). One record per direction of every road: the centre line of the lane next to the left kerb of that direction (traffic keeps left),
resampled as the file has it (stations 2-3 m apart), in the order of travel.
Usage: python -I Tools/vehicles/export_lane_samples.py <road_graph.json> <out.hln> [max roads, 0 = all]
File (little endian): 'HLN1', int32 lanes; per lane: int32 road uid, int32 cls, int32 structure (0 none 1 bridge 2 tunnel 3 viaduct 4 river 5 ford), int32 direction (+1 / -1),
float32 speed km/h, float32 lane width, int32 key length + key bytes, int32 n, then 13 float32 arrays of n values: x y z eL eR vL vR bL bR dL dR curv grade
(eL / eR: distance from the lane centre to the drivable edge on the left / right OF TRAVEL, vL / vR: usable verge beyond it, bL / bR: what lies beyond (0 open, 1 wall, 2 cut, 3 drop),
dL / dR: drop height, curv: signed curvature in the direction of travel (+ right), grade: dz/ds in the direction of travel)."""
import json, struct, sys
import numpy as np

STRUCT = {'none': 0, 'bridge': 1, 'tunnel': 2, 'viaduct': 3, 'river': 4, 'ford': 5}


def main():
    src, dst = sys.argv[1], sys.argv[2]
    limit = int(sys.argv[3]) if len(sys.argv) > 3 else 0
    g = json.load(open(src))
    roads = g['roads']
    lanes = []
    for r in roads:
        n = r['n']
        if n < 3: continue
        A = {k: np.asarray(r[k], dtype=np.float64) for k in ('x', 'y', 'z', 'hdg', 'curv', 'grade', 'hw', 'el', 'er', 'vl', 'vr', 'dl', 'dr', 'bl', 'br') if k in r}
        lf, lb = int(r.get('lanes_fwd', 1)), int(r.get('lanes_bwd', 1))
        if r.get('oneway', 0) == 1: lb = 0
        if r.get('oneway', 0) == -1: lf = 0
        nl = max(1, lf + lb)
        lw = 2.0 * A['hw'] / nl
        for direction in (1, -1):
            if (direction == 1 and lf == 0) or (direction == -1 and lb == 0): continue
            if direction == 1:
                d = A['hw'] - lw * 0.5                                    # lane 0, next to the left edge of the direction of increasing s
            else:
                d = -A['hw'] + lw * 0.5                                   # the lane next to the right edge of the reference frame = the left kerb of the way back
            left = np.stack([np.sin(A['hdg']), -np.cos(A['hdg'])], axis=1)    # left of the direction of increasing s (Docs/ROAD_GRAPH_SCHEMA.md)
            x = A['x'] + d * left[:, 0]
            y = A['y'] + d * left[:, 1]
            z = A['z']
            if direction == 1:
                eL, eR = A['el'] - d, A['er'] + d
                vL, vR, bL, bR, dL, dR = A['vl'], A['vr'], A['bl'], A['br'], A['dl'], A['dr']
                curv, grade = A['curv'], A['grade']
                sl = slice(None)
            else:
                eL, eR = A['er'] + d, A['el'] - d                          # left of travel is the right of the reference frame
                vL, vR, bL, bR, dL, dR = A['vr'], A['vl'], A['br'], A['bl'], A['dr'], A['dl']
                curv, grade = -A['curv'], -A['grade']
                sl = slice(None, None, -1)
            cols = [x, y, z, eL, eR, vL, vR, bL, bR, dL, dR, curv, grade]
            cols = [np.ascontiguousarray(c[sl], dtype='<f4') for c in cols]
            lanes.append((r['uid'], r['cls'], STRUCT.get(r.get('structure', 'none'), 0), direction, float(r.get('speed_kmh', 50.0)), float(lw.mean()), r.get('key', '').encode('utf-8'), cols))
        if limit and len(lanes) >= limit: break
    with open(dst, 'wb') as f:
        f.write(b'HLN1')
        f.write(struct.pack('<i', len(lanes)))
        for uid, cls, st, dr, spd, lwm, key, cols in lanes:
            f.write(struct.pack('<iiiiffi', uid, cls, st, dr, spd, lwm, len(key)))
            f.write(key)
            f.write(struct.pack('<i', len(cols[0])))
            for c in cols: f.write(c.tobytes())
    tot = sum(len(l[7][0]) for l in lanes)
    print('wrote %s: %d lanes, %d stations' % (dst, len(lanes), tot))


if __name__ == '__main__':
    main()
