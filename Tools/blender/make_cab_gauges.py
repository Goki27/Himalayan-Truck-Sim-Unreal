"""Data/Vehicles/cab_gauges.json: the needle data of the drivable trucks' dash gauges, from the rig reports of the Unity project (the numbers Docs/TRUCK_GAUGES.md lists). Run in Blender only for its Python:

  blender -b --factory-startup --python Tools/blender/make_cab_gauges.py -- [--out <file>] [--rename Kraz250=Yak250,...]

The pawn (HtsTruckPawn::LoadCabNeedles) matches "model" with the folder of the Body mesh (/Game/HimalayanTruckSim/Vehicles/<model>/Body); after a content folder rename pass --rename old=new.
Per needle: pivot = the needle's rotation centre, axis = the dial normal (towards the driver), both in the static mesh's own space as UE shows it (the parts are imported at the model origin with
their geometry in model space): UE art space (cm) = (x, -y, z) * 100 of the report's Blender metres. Angle = zero_deg + (full_deg - zero_deg) * (value - min) / (max - min), positive = clockwise
as the driver sees it (UE turns clockwise about an axis seen from its tip, and the axis points at the driver), from the imported pose, which is the rest pose (value = min).
"""
import json, math, os, sys

ARGV = sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else []


def opt(flag, default):
    return ARGV[ARGV.index(flag) + 1] if flag in ARGV else default


OUT = opt('--out', os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'Data', 'Vehicles', 'cab_gauges.json'))
RENAME = dict(p.split('=') for p in opt('--rename', '').split(',') if p)
TRUCKS = 'D:/HimalayanTruckSim/Assets/_MAIN_DoNotDelete/HimalayanTruckSim/Art/Trucks'
MODELS = ('Kraz250', 'Kraz250Dump', 'Kraz250Tanker', 'Kraz250Cement', 'Kraz250Mixer', 'Magirus290', 'CT680')
# report channel -> the sim's source name; a channel that is not here has no sim value yet and stays out (its needle stays at rest)
SOURCE = {'speed': 'speed_kmh', 'rpm': 'rpm', 'air': 'air_bar', 'air2': 'air_bar', 'fuel': 'fuel_frac', 'coolant': 'coolant_c', 'oil': 'oil_bar', 'volts': 'volts'}


def needle(model, g):
    n = g['normal_blender']; ln = math.sqrt(sum(c * c for c in n)); p = g['pivot_blender']
    assert 0.99 < ln < 1.01, '%s %s: axis length %s' % (model, g['name'], ln)
    return {'part': g['name'], 'source': SOURCE[g['channel']],
            'pivot': [round(p[0] * 100, 2), round(-p[1] * 100, 2), round(p[2] * 100, 2)],
            'axis': [round(n[0] / ln, 4), round(-n[1] / ln, 4), round(n[2] / ln, 4)],
            'zero_deg': 0.0, 'full_deg': float(g['sweep']), 'min': float(g['min']), 'max': float(g['max'])}


models = []
for m in MODELS:
    rep = json.load(open('%s/%s/%s_report.json' % (TRUCKS, m, m)))
    ns = [needle(m, g) for g in rep['gauges'] if g['channel'] in SOURCE]
    assert ns, '%s: no needles' % m
    models.append({'model': RENAME.get(m, m), 'needles': ns})
doc = {'note': 'Needles of the dash gauges, in the static mesh space of the imported Gauge_* parts (cm, UE axes). angle = zero_deg + (full_deg - zero_deg) * clamp((value - min) / (max - min), 0, 1), '
               'positive = clockwise as the driver sees it. Made by Tools/blender/make_cab_gauges.py.', 'models': models}
with open(OUT, 'w', newline='\n') as f:
    json.dump(doc, f, indent=1); f.write('\n')
for m in models: print('CABGAUGES', m['model'], len(m['needles']), 'needles')
