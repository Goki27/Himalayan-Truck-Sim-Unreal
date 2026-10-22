"""Builds Data/Vehicles/catalogue.json from the Unity truck exports (rig reports, TruckSpec assets, TruckCatalog) and the prepared Indian vehicles
(Data/Assets/Indian/manifest.json). The JSON is the readable source of the vehicle data assets: Tools/vehicles/ue_make_vehicle_assets.py (run in the editor)
creates UHtsVehicleSpec / UHtsVehicleDef assets and the UHtsVehicleCatalogue from it. Offline, numpy-free, LF.

Usage: python -I Tools/vehicles/build_vehicle_data.py
Conventions: vehicle space X forward, Y right, Z up, metres, origin on the ground. The Unity reports are Unity space (x right, y up, z forward).
Numbers that differ from the Unity game on purpose are marked 'UE:' (real engine / axle numbers of the proof sprint, centre of gravity from the front axle share).
"""
import json, os, re

UNITY = 'D:/HimalayanTruckSim/Assets/_MAIN_DoNotDelete/HimalayanTruckSim'
ROOT = 'D:/HimalayanTruckSim_UE/HimalayanTruckSim'
OUT = ROOT + '/Data/Vehicles/catalogue.json'
INDIAN = ROOT + '/Data/Assets/Indian'


def parse_yaml_flat(text):
    """The Unity assets are flat 'key: value' lists plus one list (gearRatios); that is all we need."""
    d, key = {}, None
    for line in text.splitlines():
        m = re.match(r'^  (\w+):\s*(.*)$', line)
        if m:
            key = m.group(1)
            v = m.group(2).strip()
            d[key] = [] if v == '' else v
            continue
        m = re.match(r'^  - (.*)$', line)
        if m and key and isinstance(d.get(key), list):
            d[key].append(float(m.group(1)))
    return d


def num(v, default=0.0):
    try: return float(v)
    except Exception: return default


def catalog():
    t = open(UNITY + '/Resources/Content/TruckCatalog.asset', encoding='utf-8').read()
    out = {}
    for m in re.finditer(r'  - id: (\w+)\n((?:    .*\n)+)', t):
        out[m.group(1)] = dict(re.findall(r'    (\w+): (.*)', m.group(2)))
    return out


def hubs_to_axles(rep):
    """Sim wheel order: axle 0 left, axle 0 right, axle 1 left ..., axles from the front. Returns (axles, art_hubs) with art_hubs in sim wheel order."""
    h = rep['hubs']
    by_x = {}
    for name, v in h.items():
        ux, uy, uz = v['unity']
        by_x.setdefault(round(uz, 1), []).append((name, ux, uy, uz, v['radius'], v['width']))
    axles, art = [], []
    for z in sorted(by_x, reverse=True):
        wheels = sorted(by_x[z], key=lambda w: w[1])          # left (negative unity x) first
        assert len(wheels) == 2, (z, wheels)
        l, r = wheels
        axles.append({'X': round((l[3] + r[3]) / 2, 4), 'HalfTrack': round((abs(l[1]) + abs(r[1])) / 2, 4), 'TyreRadius': round((l[4] + r[4]) / 2, 4), 'TyreWidth': round((l[5] + r[5]) / 2, 3)})
        art.append({'mesh': l[0], 'hub': [l[3], l[1], l[2]]})
        art.append({'mesh': r[0], 'hub': [r[3], r[1], r[2]]})
    return axles, art


def box_from(c):
    """Unity collider (centre x right, y up, z forward; size likewise) -> (centre, size) in vehicle space."""
    return [c['centre'][2], c['centre'][0], c['centre'][1]], [c['size'][2], c['size'][0], c['size'][1]]


def union_boxes(boxes):
    lo = [min(b[0][i] - b[1][i] / 2 for b in boxes) for i in range(3)]
    hi = [max(b[0][i] + b[1][i] / 2 for b in boxes) for i in range(3)]
    return [round((lo[i] + hi[i]) / 2, 3) for i in range(3)], [round(hi[i] - lo[i], 3) for i in range(3)]


# UE: per truck the things the Unity game did not model or modelled as a rough figure
TRUCKS = [
    # id,                  folder,           unity spec,            kerb t, max cargo t, front share empty, cargo x, cargo z, note
    dict(id='heavy_kraz250', folder='Kraz250', spec='heavy_kraz250', kerb=12.7, cargo=14.5, front=0.37, cargo_x=-1.85, cargo_z=1.9, cog_z=(1.25, 1.65)),
    dict(id='heavy_kraz250_dump', folder='Kraz250Dump', spec='heavy_kraz250_dump', kerb=12.9, cargo=11.5, front=0.38, cargo_x=-1.1, cargo_z=2.2, cog_z=(1.25, 1.7)),
    dict(id='heavy_kraz250_tanker', folder='Kraz250Tanker', spec='heavy_kraz250_tanker', kerb=12.9, cargo=11.5, front=0.36, cargo_x=-1.9, cargo_z=2.1, cog_z=(1.25, 1.65)),
    dict(id='heavy_kraz250_cement', folder='Kraz250Cement', spec='heavy_kraz250_cement', kerb=13.4, cargo=13.0, front=0.36, cargo_x=-1.9, cargo_z=2.3, cog_z=(1.3, 1.8)),
    dict(id='heavy_kraz250_mixer', folder='Kraz250Mixer', spec='heavy_kraz250_mixer', kerb=14.0, cargo=12.5, front=0.38, cargo_x=-1.3, cargo_z=2.4, cog_z=(1.4, 1.9)),
    dict(id='heavy_magirus290', folder='Magirus290', spec='heavy_magirus290', kerb=11.0, cargo=15.0, front=0.40, cargo_x=-1.76, cargo_z=2.1, cog_z=(1.2, 1.65)),
    dict(id='artic_ct680', folder='CT680', spec='artic_ct680', kerb=9.1, cargo=0.0, front=0.60, cargo_x=0.0, cargo_z=1.0, cog_z=(1.15, 1.15)),
]

KRAZ_ENGINE = dict(PeakTorqueNm=1570.0, Horsepower=400.0, bTurbo=True)       # UE: the real YaMZ-7511 class engine (the Unity game used a worn 240 hp / 883 Nm figure)
GEARS_KRAZ = [11.2, 7.9, 5.6, 4.0, 2.9, 2.05, 1.45, 1.0, 0.75]               # UE: proof-sprint 9-speed box


def build_truck(t, cat, specs_cache):
    rep = json.load(open('%s/Art/Trucks/%s/%s_report.json' % (UNITY, t['folder'], t['folder'])))
    us = parse_yaml_flat(open('%s/Data/Specs/%s.asset' % (UNITY, t['spec']), encoding='utf-8').read())
    ce = cat[t['id']]
    axles, art = hubs_to_axles(rep)
    cols = {c['name']: box_from(c) for c in rep['colliders']}
    is_tractor = t['id'].startswith('artic')
    is_kraz = 'kraz' in t['id']
    spec = {
        'DisplayName': ce['displayName'],
        'bHasEngine': True,
        'KerbTonnes': t['kerb'], 'MaxCargoTonnes': t['cargo'],
        'CogHeightEmpty': t['cog_z'][0], 'CogHeightLoaded': t['cog_z'][1],
    }
    # centre of gravity along the truck from the share of the weight on the steer axle (lever rule over the steer axle and the mean of the others)
    xa = axles[0]['X']
    xb = sum(a['X'] for a in axles[1:]) / (len(axles) - 1)
    cog_e = xb + t['front'] * (xa - xb)
    if t['cargo'] > 0:
        cog_l = (t['kerb'] * cog_e + t['cargo'] * t['cargo_x']) / (t['kerb'] + t['cargo'])
        cog_zl = (t['kerb'] * t['cog_z'][0] + t['cargo'] * t['cargo_z']) / (t['kerb'] + t['cargo'])
        spec['CogHeightLoaded'] = round(max(t['cog_z'][1], cog_zl), 3)
    else:
        cog_l = cog_e
    spec['CogXEmpty'] = round(cog_e, 3); spec['CogXLoaded'] = round(cog_l, 3)
    if is_tractor:
        spec['BodyBoxCentre'] = [-0.25, 0.0, 0.85]; spec['BodyBoxSize'] = [8.3, 2.5, 0.7]       # proof-sprint boxes (frame and tanks, floored 0.5 m over the road)
        spec['CabBoxCentre'] = [1.9, 0.0, 1.85]; spec['CabBoxSize'] = [4.0, 2.5, 2.3]
        fw = rep['lamps']['Loc_FifthWheel']; spec['FifthWheel'] = [fw[2], fw[0], fw[1]]
    else:
        bc, bs = cols['Collider_Body']
        spec['BodyBoxCentre'], spec['BodyBoxSize'] = [round(v, 3) for v in bc], [round(v, 3) for v in bs]
        cc, cs = union_boxes([cols['Collider_Cab'], cols['Collider_Bonnet']])
        spec['CabBoxCentre'], spec['CabBoxSize'] = cc, cs
    # axles: steer front axle, driven tandem
    for i, a in enumerate(axles):
        a['bSteered'] = i == 0
        a['bDriven'] = i > 0
        a['bParkingBrake'] = i > 0
        a['MaxSteerDeg'] = 38.0 if (i == 0 and is_tractor) else 36.0 if i == 0 else 0.0
        a['Travel'] = 0.22 if i == 0 else 0.24
        a['DampingBump'] = 0.25; a['DampingRebound'] = 0.4
        a['AntiRoll'] = 0.8 if i == 0 else 0.6
    spec['Axles'] = axles
    spec.update({'TyreGrip': num(us.get('tyreGrip'), 0.8), 'RollingResistance': num(us.get('rollingResistance'), 0.008), 'DragArea': num(us.get('dragArea'), 7.6)})
    if is_kraz:
        spec.update(KRAZ_ENGINE)
        spec.update({'IdleRpm': 600.0, 'PeakTorqueRpm': 1300.0, 'RatedRpm': 1900.0, 'RedlineRpm': 2200.0, 'GearRatios': GEARS_KRAZ, 'ReverseRatio': 11.0, 'FinalDrive': 5.11,
                     'DrivetrainEfficiency': 0.87, 'ShiftTime': 0.6, 'UpshiftRpm': 1850.0, 'UpshiftRpmLight': 1450.0, 'DownshiftRpm': 1000.0, 'ClutchEngageRpm': 850.0, 'StartGear': 1,
                     'GovernorKmh': 85.0, 'MaxBrakeDecelG': 0.40, 'BrakeApplyTime': 0.5, 'ExhaustBrakeTorqueFraction': 0.7, 'RollingResistance': 0.009})
    else:
        spec.update({'PeakTorqueNm': num(ce['torqueNm']), 'Horsepower': num(ce['horsepower']), 'bTurbo': ce.get('turbo', '0') == '1',
                     'IdleRpm': num(us['idleRpm']), 'PeakTorqueRpm': num(us['peakTorqueRpm']), 'RatedRpm': num(us['ratedRpm']), 'RedlineRpm': num(us['redlineRpm']),
                     'IdleTorqueFraction': num(us['idleTorqueFraction']), 'FrictionTorqueFraction': num(us['frictionTorqueFraction']), 'RevUpTime': num(us['revUpTime']),
                     'TurboLag': num(us['turboLag']), 'TurboOffTorque': num(us['turboOffTorque']), 'GearRatios': us['gearRatios'], 'ReverseRatio': num(us['reverseRatio']),
                     'FinalDrive': num(us['finalDrive']), 'DrivetrainEfficiency': num(us['drivetrainEfficiency']), 'ShiftTime': num(us['shiftTime']),
                     'UpshiftRpm': num(us['upshiftRpm']), 'UpshiftRpmLight': num(us['upshiftRpmLight']), 'DownshiftRpm': num(us['downshiftRpm']), 'ClutchEngageRpm': num(us['clutchEngageRpm']),
                     'StartGear': int(num(us['startGear'])), 'GovernorKmh': num(us['governorKmh']), 'MaxBrakeDecelG': num(us['maxBrakeDecelG']), 'BrakeApplyTime': num(us['brakeApplyTime']),
                     'EngineBrakeLevels': int(num(us['engineBrakeLevels'])), 'ExhaustBrakeTorqueFraction': num(us['exhaustBrakeTorqueFraction']), 'ParkingBrakeG': num(us['parkingBrakeG'])})
    spec['bABS'] = False
    spec['LoadSensitivity'] = 0.1
    # the Unity-only numbers kept for the brake / air / fuel models that come next
    spec['_unity'] = {k: us[k] for k in ('brakeThermalMassKJ', 'brakeCooling', 'ambientTemperature', 'warningTemperature', 'fadeStartTemperature', 'fadeFullTemperature', 'minBrakeEffectiveness',
                                           'airMaxBar', 'airCompressorBarPerSec', 'airPerApplication', 'airWarningBar', 'airWeakBar', 'bsfc', 'idleFuelLitresPerHour', 'drivenLoadShare') if k in us}
    parts = ['Steering_Wheel', 'Mirror_L', 'Mirror_R'] + [o for o in rep['lods']['Lv0']['objects'] if o.startswith('Gauge_')]
    sz = rep['size_unity']
    d = {
        'id': t['id'], 'folder': t['folder'], 'name': ce['displayName'], 'role': 'Tractor' if is_tractor else 'PlayerTruck', 'tier': int(ce['tier']),
        'description': ce.get('description', '').strip("'"), 'drivable': True,
        'body': '/Game/HimalayanTruckSim/Vehicles/%s/Body' % t['folder'], 'body_lod1': '/Game/HimalayanTruckSim/Vehicles/%s/Body__Lv1' % t['folder'],
        'body_lod2': '/Game/HimalayanTruckSim/Vehicles/%s/Body__Lv2' % t['folder'], 'art_yaw': -90.0, 'art_dir': '/Game/HimalayanTruckSim/Vehicles/%s/' % t['folder'],
        'wheels': art, 'parts': parts,
        'camera_eye': [rep['lamps']['Loc_CamEye'][2], rep['lamps']['Loc_CamEye'][0], rep['lamps']['Loc_CamEye'][1]],
        'camera_hood': [rep['lamps']['Loc_CamHood'][2], rep['lamps']['Loc_CamHood'][0], rep['lamps']['Loc_CamHood'][1]],
        'size_m': [sz['length_z'], sz['width_x'], sz['height_y']], 'tris_lod0': rep['lods']['Lv0']['tris'],
        'source': rep.get('source', ''), 'notes': 'Unity export %s (rig report %s_report.json); LHD as modelled. Public name is fictional (never the maker).' % (rep.get('exported', ''), t['folder']),
        'spec': spec,
    }
    if t['id'] == 'artic_ct680':
        d['notes'] += ' OPEN: the chrome badge on the grille of the FBX body is still there (the Unity game swapped in CT680_Body*_NoBadge meshes, 171/42/13 triangles cut): cut it before any public shot.'
    return d


VEH_ROLES = {'Car_Hatch_A': 'TrafficCar', 'Car_Hatch_B': 'TrafficCar', 'Car_Hatch_C': 'TrafficCar', 'Car_SUV_A': 'TrafficCar', 'Car_SUV_B': 'TrafficCar', 'Car_SUV_C': 'TrafficCar',
             'Car_MPV_A': 'TrafficCar', 'Car_MPV_B': 'TrafficCar', 'Van_Cargo_A': 'TrafficVan', 'Van_Mini_A': 'TrafficVan', 'Van_Panel_A': 'TrafficVan', 'Van_Panel_B': 'TrafficVan',
             'Van_Panel_C': 'TrafficVan', 'AutoRickshaw_A': 'ThreeWheeler', 'Bike_Sport_A': 'TwoWheeler'}
# facing found in the showroom (Maps/Showroom, 2026-10-22): these meshes have the nose on -X after the Blender prep
ART_YAW = {'Van_Cargo_A': 180.0, 'Van_Panel_A': 180.0, 'Van_Panel_B': 180.0, 'Bike_Sport_A': 180.0}
# open issues seen in the showroom
VEH_ISSUES = {'Car_SUV_A': 'BROKEN: the prepared mesh is 5.1 x 0.7 x 1.6 m and lies on its side (the prep script rotated it wrongly); needs a re-prep from the source before it can be used.',
              'Car_Hatch_A': 'Lime paint; windows are opaque grey (glass material not transparent); 604k triangles / 50 materials: too heavy for traffic as is.',
              'Car_Hatch_C': 'Lime paint; windows opaque grey; 634k triangles.',
              'Car_SUV_B': 'Maker logo and model name are in the textures (badge, plate lettering): remove before any public shot.',
              'Car_SUV_C': 'Maker logo and model name are in the textures: remove before any public shot.',
              'Car_MPV_A': 'Maker logo and model name are in the textures: remove before any public shot.',
              'Car_MPV_B': 'Maker logo and model name are in the textures: remove before any public shot; windows black.',
              'Van_Panel_C': 'Maker name on the plate and bonnet; 1.0 M triangles.',
              'Van_Mini_A': '942k triangles.'}
VEH_NAMES = {'Car_Hatch_A': 'Small hatchback A', 'Car_Hatch_B': 'Small hatchback B', 'Car_Hatch_C': 'Small hatchback C', 'Car_SUV_A': 'SUV A', 'Car_SUV_B': 'SUV B', 'Car_SUV_C': 'Compact SUV',
             'Car_MPV_A': 'People carrier A', 'Car_MPV_B': 'People carrier B', 'Van_Cargo_A': 'Mini cargo van', 'Van_Mini_A': 'Minibus van', 'Van_Panel_A': 'Panel van A', 'Van_Panel_B': 'Panel van B',
             'Van_Panel_C': 'Passenger van', 'AutoRickshaw_A': 'Auto-rickshaw', 'Bike_Sport_A': 'Sport motorbike'}


def build_indian():
    man = json.load(open(INDIAN + '/manifest.json'))
    out = []
    for key, rec in sorted(man.items(), key=lambda kv: kv[1].get('name', '')):
        n = rec.get('name')
        if rec.get('category') != 'Vehicles' or n not in VEH_ROLES: continue
        dims = rec.get('dims_m') or [0, 0, 0]
        out.append({'id': 'traffic_' + n.lower(), 'folder': n, 'name': VEH_NAMES[n], 'role': VEH_ROLES[n], 'tier': 0, 'description': '', 'drivable': False,
                    'body': '/Game/HimalayanTruckSim/Indian/Vehicles/%s/SM_IN_%s' % (n, n), 'art_yaw': ART_YAW.get(n, 0.0), 'wheels': [], 'parts': [],
                    'size_m': dims, 'tris_lod0': rec.get('tris') or 0, 'materials': rec.get('materials') or 0,
                    'source': 'Producer-supplied model, prepared by Tools/blender/prepare_assets.py (units to metres, one mesh, nose on +X, brand marks removed); original: %s' % rec.get('source'),
                    'notes': 'One mesh (wheels not separate). ' + '; '.join(rec.get('notes') or []) + ((' ' + VEH_ISSUES[n]) if n in VEH_ISSUES else ''), 'spec': None, 'broken': n == 'Car_SUV_A'})
    return out


if __name__ == '__main__':
    cat = catalog()
    vehicles = [build_truck(t, cat, {}) for t in TRUCKS] + build_indian()
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    with open(OUT, 'w', encoding='utf-8', newline='\n') as f:
        json.dump({'vehicles': vehicles}, f, indent=1)
    for v in vehicles:
        s = v.get('spec')
        print('%-24s %-12s %5.1f x %4.1f x %4.1f m  tris %7d  %s' % (v['id'], v['role'], v['size_m'][0], v['size_m'][1], v['size_m'][2], v['tris_lod0'],
              ('kerb %.1f t cargo %.1f t cogX %.2f/%.2f axles %d' % (s['KerbTonnes'], s['MaxCargoTonnes'], s['CogXEmpty'], s['CogXLoaded'], len(s['Axles']))) if s else ''))
    print('wrote', OUT)
