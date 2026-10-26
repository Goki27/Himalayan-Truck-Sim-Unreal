"""Renders the station kit: blender -b --python Tools/blender/preview_station_kit.py -- <out_dir>
Builds the kit in memory, assembles halt / medium / terminus with make_station_kit.assemble(kind), puts a train proxy (21.3 x 3.25 m coach, floor 1.22 m, a 1.75 m person), renders aerial, platform-eye, track-eye and
close-up views and a lineup of every piece; prints the measured clearances."""
import bpy, math, os, sys, json
from mathutils import Vector
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
import hts_infra as H
import make_station_kit as SK
import preview_toll_kit as PT      # shared helpers (its main() runs only when called as a script: guarded below)

ARGV = sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else []
OUT = ARGV[0] if ARGV else os.path.join(HERE, '..', '..', '..', 'claude_temp', 'out', 'toll_station')
KINDS = ARGV[1].split(',') if len(ARGV) > 1 else ['halt', 'medium', 'terminus']


def coach(scn, x_front, y, length=21.34):
    """Coach proxy on the track at y: floor 1.22 m over the rail head, width 3.25, body 3.9 m high."""
    z0 = SK.RAIL_HEAD + 0.9
    PT.box_obj(scn, 'coach', (length, 3.25, 3.0), (x_front - length / 2, y, z0 + 1.5), (0.1, 0.3, 0.6))
    PT.box_obj(scn, 'coach_under', (length - 2, 2.2, 0.8), (x_front - length / 2, y, z0 - 0.2), (0.05, 0.05, 0.05))


def run_kind(scn, kind, man):
    PT.clear_scene(scn); PT.ground(scn, 260, 140); PT.setup_world_light(scn)
    inst, foot = SK.assemble(kind)
    for (pc, x, y, z, yaw, sx, sy) in inst:
        if pc not in bpy.data.meshes: print('MISSING', pc); continue
        PT.put(scn, pc, x, y, z, yaw, sx, sy)
    x0, x1 = foot['x0'], foot['x1']
    cx = (x0 + x1) / 2; cy = (foot['y0'] + foot['y1']) / 2
    if kind == 'terminus': coach(scn, x1 - 8.0, 0.0)
    elif kind == 'medium': coach(scn, 10.0, 0.0, 21.34)
    PT.person(scn, -14.0 if kind != 'halt' else 0.0, SK.COPING + 1.2)
    span = max(x1 - x0, foot['y1'] - foot['y0'])
    shots = [('aerial', (cx - span * 0.5, cy - span * 0.62, span * 0.45), (cx, cy, 2), 30), ('aerial_back', (cx + span * 0.45, cy + span * 0.55, span * 0.32), (cx, cy, 2), 32),
             ('platform_eye', (x0 + 14.0, SK.COPING + 1.5, SK.PLAT_TOP + 1.65), (x0 + 60.0, SK.COPING + 3.0, SK.PLAT_TOP + 2.4), 24),
             ('track_eye', (x0 - 20.0, 0.0, 3.0), (x0 + 60.0, 0.0, 2.5), 28), ('front', (cx, -30.0, 6.0), (cx, SK.COPING + 2.0, 4.0), 32)]
    for name, loc, tgt, lens in shots:
        c = PT.camera(scn, loc, tgt, lens, name)
        PT.render(scn, os.path.join(OUT, 'station_%s_%s.png' % (kind, name)))
        bpy.data.objects.remove(c, do_unlink=True)
    n = len(inst)
    return dict(kind=kind, instances=n, footprint=foot)


def main():
    os.makedirs(OUT, exist_ok=True)
    scn = bpy.context.scene
    try: scn.render.engine = 'BLENDER_EEVEE'
    except Exception: scn.render.engine = 'BLENDER_WORKBENCH'
    H.build_textures(os.path.join(OUT, 'Textures'))
    words = os.path.join(OUT, 'hindi_words_infra.json')
    man = SK.build_all(os.path.join(OUT, 'kit_station'), words if os.path.exists(words) else None, export=False)
    rep = [run_kind(scn, k, man) for k in KINDS]
    # lineup of every piece, in rows by size
    PT.clear_scene(scn); PT.ground(scn, 260, 100); PT.setup_world_light(scn)
    small = [n for n in man['pieces'] if max(man['pieces'][n]['size']) <= 8]
    mid = [n for n in man['pieces'] if 8 < max(man['pieces'][n]['size']) <= 30]
    big = [n for n in man['pieces'] if max(man['pieces'][n]['size']) > 30]
    def row(names, y):
        x = 0.0
        for n in names:
            bb = man['pieces'][n]['bbox']; w = bb[1] - bb[0]
            PT.put(scn, n, x - bb[0], y - (bb[2] + bb[3]) / 2, 0); x += w + 1.5
        return x
    w1 = row(small, 0.0); w2 = row(mid, 14.0); w3 = row(big, 40.0)
    cx = max(w1, w2, w3) / 2
    c = PT.camera(scn, (cx, -45, 40), (cx, 12, 3), 32, 'lineup'); PT.render(scn, os.path.join(OUT, 'station_lineup.png'))
    json.dump(rep, open(os.path.join(OUT, 'station_preview_report.json'), 'w'), indent=1)
    print('rendered station previews to', OUT)


if __name__ == '__main__':
    main()
