"""Data/Vehicles/cab_gauges.json: the needles of the drivable trucks' dash gauges (the Gauge_* parts), from the rig reports of the Unity project (the numbers of Docs/TRUCK_GAUGES.md). Run in Blender only for its Python:

  blender -b --factory-startup --python Tools/blender/make_cab_gauges.py -- [--out <file>] [--rename Kraz250=Yak250,...]

Read by AHtsTruckPawn::LoadCabNeedles (HUD session): "folder" = the folder of the Body mesh (/Game/HimalayanTruckSim/Vehicles/<folder>/Body), after a content folder rename pass --rename old=new
(Tests/VehicleCore/Test_CabGauges.cpp fails for a folder that is not a drivable folder of the catalogue). Per needle: angle = sweep_deg * clamp01((value - min) / (max - min)) about the dial normal, positive =
clockwise as the driver sees it; pivot and axis (towards the driver) in vehicle space, metres: x forward, y right, z up = (-y, -x, z) of the report's Blender metres.
"""
import json, math, os, sys

ARGV = sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else []


def opt(flag, default):
    return ARGV[ARGV.index(flag) + 1] if flag in ARGV else default


OUT = opt('--out', os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'Data', 'Vehicles', 'cab_gauges.json'))
RENAME = dict(p.split('=') for p in opt('--rename', '').split(',') if p)
TRUCKS = 'D:/HimalayanTruckSim/Assets/_MAIN_DoNotDelete/HimalayanTruckSim/Art/Trucks'
RHD = 'D:/HimalayanTruckSim_UE/assets/trucks_rhd'                    # the right-hand-drive cabs (make_rhd_cabs.py): the report with the pivots / axes mirrored replaces the Unity one
FOLDERS = ('Kraz250', 'Kraz250Dump', 'Kraz250Tanker', 'Kraz250Cement', 'Kraz250Mixer', 'Magirus290', 'CT680')
# report channel -> the sim's source name; a channel that is not here has no sim value yet and stays out (its needle rests)
SOURCE = {'speed': 'speed_kmh', 'rpm': 'rpm', 'air': 'air_bar', 'air2': 'air_bar', 'fuel': 'fuel_frac', 'coolant': 'coolant_c', 'oil': 'oil_bar', 'volts': 'volts'}
ABOUT = ("The needles of the cab's own gauges (the Gauge_* parts of each model), turned from the sim by AHtsTruckPawn::UpdateCabNeedles. Source: Docs/TRUCK_GAUGES.md (vehicles session), made by "
         "Tools/blender/make_cab_gauges.py. angle = sweep_deg * clamp01((value - min) / (max - min)) about the dial normal, positive = clockwise as the driver sees it; pivot and axis in vehicle space "
         "(m, x forward, y right, z up). source: speed_kmh, rpm, air_bar, fuel_frac, coolant_c, oil_bar, volts; a needle with no sim value (amp, temperatures, boost ...) is left out and rests.")


def num(v):
    return ('%g' % v) if v == int(v) else repr(round(v, 3))


def vec(v):
    return '[' + ', '.join('%.3f' % c for c in v) + ']'


def needle(folder, g):
    n = g['normal_blender']; ln = math.sqrt(sum(c * c for c in n)); p = g['pivot_blender']
    assert 0.99 < ln < 1.01, '%s %s: axis length %s' % (folder, g['name'], ln)
    return ('{ "part": "%s", "source": "%s", "min": %s, "max": %s, "sweep_deg": %s, "pivot": %s, "axis": %s }'
            % (g['name'], SOURCE[g['channel']], num(g['min']), num(g['max']), num(g['sweep']), vec((-p[1], -p[0], p[2])), vec((-n[1] / ln, -n[0] / ln, n[2] / ln))))


blocks = []
for f in FOLDERS:
    rhd = '%s/%s/%s_report.json' % (RHD, f, f)
    rep = json.load(open(rhd if os.path.exists(rhd) else '%s/%s/%s_report.json' % (TRUCKS, f, f)))
    ns = [needle(f, g) for g in rep['gauges'] if g['channel'] in SOURCE]
    assert ns, '%s: no needles' % f
    blocks.append('  {\n   "folder": "%s",\n   "needles": [\n    %s\n   ]\n  }' % (RENAME.get(f, f), ',\n    '.join(ns)))
text = '{\n "_about": %s,\n "models": [\n%s\n ]\n}\n' % (json.dumps(ABOUT), ',\n'.join(blocks))
json.loads(text)                                                   # the hand-formatted text must parse
with open(OUT, 'w', newline='\n') as fh: fh.write(text)
print('CABGAUGES', len(blocks), 'models', sum(b.count('"part"') for b in blocks), 'needles')
