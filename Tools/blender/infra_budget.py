"""Triangle and draw budget of the assembled plazas and stations (Blender, headless): blender -b --python Tools/blender/infra_budget.py -- [out.json]
Builds both kits in memory and assembles a plaza of 2, 4 and 6 lanes and the three station kinds with the same recipes the C++ placer uses; prints per assembly the instance count, the triangles in view if everything
is drawn (Nanite draws only what the screen needs: the number is the worst case of the source data), the distinct meshes (one instanced draw each when not Nanite) and the material slots. Docs/TOLL_AND_STATION.md section 7."""
import bpy, os, sys, json
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
import hts_infra as H
import make_toll_kit as TK
import make_station_kit as SK

ARGV = sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else []
WORK = os.path.join(HERE, '..', '..', '..', 'claude_temp', 'out', 'toll_station', 'budget_tmp')


def report(label, inst, man):
    tris = 0; meshes = {}; slots = set(); nanite_tris = 0
    for (pc, x, y, z, yaw, sx, sy) in inst:
        for n in (pc, man['pieces'].get(pc, {}).get('glass_companion')):
            if not n or n not in man['pieces']: continue
            p = man['pieces'][n]
            tris += p['tris']; meshes[n] = meshes.get(n, 0) + 1; slots.update(p['slots'])
            if p['group'] != 'glass': nanite_tris += p['tris']
    return dict(label=label, instances=sum(meshes.values()), meshes=len(meshes), triangles=tris, nanite_triangles=nanite_tris, glass_triangles=tris - nanite_tris, materials=len(slots),
                heaviest=sorted(((m, c * man['pieces'][m]['tris']) for m, c in meshes.items()), key=lambda t: -t[1])[:5])


def main():
    words = os.path.join(HERE, 'infra_words_outlines.json')
    toll = TK.build_all(os.path.join(WORK, 'toll'), words, export=False)
    stn = SK.build_all(os.path.join(WORK, 'station'), words, export=False)
    out = []
    for n in (2, 4, 6): out.append(report('toll plaza %d lanes (with fences, lamps, office, approach furniture)' % n, TK.assemble(n, 3.5, doubles=(1,) if n > 1 else ()), toll))
    for kind in ('halt', 'medium', 'terminus'): out.append(report('station %s' % kind, SK.assemble(kind)[0], stn))
    for r in out:
        print('BUDGET %-62s %5d instances %3d meshes %9d tris (Nanite %9d, glass %6d) %2d materials' % (r['label'], r['instances'], r['meshes'], r['triangles'], r['nanite_triangles'], r['glass_triangles'], r['materials']))
        print('       heaviest: ' + ', '.join('%s %d' % (m.replace('SM_HTS_', ''), t) for m, t in r['heaviest']))
    if ARGV: json.dump(out, open(ARGV[0], 'w'), indent=1)


main()
