"""Editor script: creates the vehicle data assets from Data/Vehicles/catalogue.json (Tests/VehicleCore/run_vehicle_data.bat catalogue):
  /Game/HimalayanTruckSim/Vehicles/Specs/DS_<id>   UHtsVehicleSpec (tuning numbers; trucks only)
  /Game/HimalayanTruckSim/Vehicles/Defs/DA_<id>    UHtsVehicleDef  (art, cameras, facts, licence notes)
  /Game/HimalayanTruckSim/Vehicles/VehicleCatalogue  UHtsVehicleCatalogue (every def)
Create-once: an existing asset is left alone (an artist may have edited it) unless D:/HimalayanTruckSim_UE/scratch/ue_make_vehicle_assets_args.json says {"force": true}.
Run: python Tools/kumaon/ue_run.py Tools/vehicles/ue_make_vehicle_assets.py   (the editor must have the HimalayanTruckSim module built with UHtsVehicleDef)."""
import json, os, re, unreal

ROOT = 'D:/HimalayanTruckSim_UE/HimalayanTruckSim'
ARGS = 'D:/HimalayanTruckSim_UE/scratch/ue_make_vehicle_assets_args.json'
FORCE = os.path.exists(ARGS) and json.load(open(ARGS)).get('force', False)
data = json.load(open(ROOT + '/Data/Vehicles/catalogue.json'))
eal = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
BASE = '/Game/HimalayanTruckSim/Vehicles'
for d in (BASE + '/Specs', BASE + '/Defs'):
    eal.make_directory(d)


def pyname(n):
    """C++ property name -> Unreal Python name (bHasEngine -> has_engine, PeakTorqueNm -> peak_torque_nm, MeshLod1 -> mesh_lod1)."""
    if re.match(r'^b[A-Z]', n): n = n[1:]
    n = re.sub(r'([a-z0-9])([A-Z])', r'\1_\2', n)
    n = re.sub(r'([A-Z]+)([A-Z][a-z])', r'\1_\2', n)
    return n.lower()


def setp(obj, name, value):
    last = None
    for cand in (pyname(name), name):
        try:
            obj.set_editor_property(cand, value)
            return
        except Exception as e:
            last = e
    raise RuntimeError('cannot set %s on %s: %s' % (name, obj.get_class().get_name(), str(last)[:160]))


def vec(v):
    return unreal.Vector(v[0], v[1], v[2])


def make(path, cls):
    name = path.rsplit('/', 1)[1]
    pkg = path.rsplit('/', 1)[0]
    if eal.does_asset_exist(path):
        if not FORCE:
            return None, eal.load_asset(path)
        eal.delete_asset(path)
    f = unreal.DataAssetFactory()
    try:
        f.set_editor_property('data_asset_class', cls)
    except Exception:
        pass
    a = tools.create_asset(name, pkg, cls, f)
    return a, a


def fill_spec(spec, s):
    for k, v in s.items():
        if k.startswith('_'): continue
        if k == 'DisplayName':
            setp(spec, k, unreal.Text(v) if hasattr(unreal, 'Text') else v)
        elif k == 'Axles':
            arr = []
            for a in v:
                ax = unreal.HtsAxle()
                for kk, vv in a.items(): setp(ax, kk, vv)
                arr.append(ax)
            setp(spec, 'Axles', arr)
        elif k in ('BodyBoxCentre', 'BodyBoxSize', 'CabBoxCentre', 'CabBoxSize', 'FifthWheel', 'Kingpin'):
            setp(spec, k, vec(v))
        else:
            setp(spec, k, v)


ROLE = {'PlayerTruck': unreal.HtsVehicleRole.PLAYER_TRUCK, 'Tractor': unreal.HtsVehicleRole.TRACTOR, 'Trailer': unreal.HtsVehicleRole.TRAILER,
        'TrafficCar': unreal.HtsVehicleRole.TRAFFIC_CAR, 'TrafficVan': unreal.HtsVehicleRole.TRAFFIC_VAN, 'TrafficTruck': unreal.HtsVehicleRole.TRAFFIC_TRUCK,
        'TrafficBus': unreal.HtsVehicleRole.TRAFFIC_BUS, 'ThreeWheeler': unreal.HtsVehicleRole.THREE_WHEELER, 'TwoWheeler': unreal.HtsVehicleRole.TWO_WHEELER}
made, defs = [], []
for v in data['vehicles']:
    vid = v['id']
    spec_asset = None
    if v.get('spec'):
        created, spec_asset = make('%s/Specs/DS_%s' % (BASE, vid), unreal.HtsVehicleSpec)
        if created is not None:
            fill_spec(created, v['spec'])
            eal.save_loaded_asset(created)
            made.append('DS_' + vid)
    created, d = make('%s/Defs/DA_%s' % (BASE, vid), unreal.HtsVehicleDef)
    if created is not None:
        setp(d, 'VehicleId', unreal.Name(vid))
        setp(d, 'DisplayName', unreal.Text(v['name']) if hasattr(unreal, 'Text') else v['name'])
        setp(d, 'Description', unreal.Text(v.get('description', '')) if hasattr(unreal, 'Text') else v.get('description', ''))
        setp(d, 'Role', ROLE[v['role']])
        setp(d, 'Tier', v['tier'])
        setp(d, 'bDrivable', v['drivable'])
        setp(d, 'TrafficWeight', float(v.get('traffic_weight', 0.0)))
        setp(d, 'ArtYawDeg', v['art_yaw'])
        if spec_asset is not None: setp(d, 'Spec', spec_asset)
        body = eal.load_asset(v['body']) if eal.does_asset_exist(v['body']) else None
        if body is not None: setp(d, 'Body', body)
        else: print('NO BODY MESH for', vid, v['body'])
        for key, prop in (('body_lod1', 'BodyLod1'), ('body_lod2', 'BodyLod2')):
            if v.get(key) and eal.does_asset_exist(v[key]): setp(d, prop, eal.load_asset(v[key]))
        wheels = []
        for w in v.get('wheels', []):
            wa = unreal.HtsWheelArt()
            p = v['art_dir'] + w['mesh']
            if eal.does_asset_exist(p): setp(wa, 'Mesh', eal.load_asset(p))
            else: print('NO WHEEL MESH', p)
            for lod, prop in (('__Lv1', 'MeshLod1'), ('__Lv2', 'MeshLod2')):
                if eal.does_asset_exist(p + lod): setp(wa, prop, eal.load_asset(p + lod))
            setp(wa, 'ArtHub', vec(w['hub']))
            wheels.append(wa)
        setp(d, 'Wheels', wheels)
        parts = []
        for name in v.get('parts', []):
            pa = unreal.HtsVehiclePart()
            setp(pa, 'Name', unreal.Name(name))
            p = v['art_dir'] + name
            if eal.does_asset_exist(p): setp(pa, 'Mesh', eal.load_asset(p)); parts.append(pa)
        setp(d, 'Parts', parts)
        if v.get('camera_eye'): setp(d, 'CameraEye', vec(v['camera_eye']))
        if v.get('camera_hood'): setp(d, 'CameraHood', vec(v['camera_hood']))
        setp(d, 'SizeM', vec(v['size_m']))
        setp(d, 'TrianglesLod0', int(v.get('tris_lod0', 0)))
        setp(d, 'MaterialSlots', int(v.get('materials', 0)))
        setp(d, 'Source', v.get('source', ''))
        setp(d, 'Notes', v.get('notes', ''))
        eal.save_loaded_asset(d)
        made.append('DA_' + vid)
    defs.append(d)

created, cat = make(BASE + '/VehicleCatalogue', unreal.HtsVehicleCatalogue)
if created is None and cat is not None and not FORCE:
    # keep an existing catalogue but make sure it lists every def
    pass
cat = cat or created
setp(cat, 'Vehicles', [x for x in defs if x is not None])
eal.save_loaded_asset(cat)
print('MADE', made)
print('CATALOGUE', cat.get_path_name(), len(defs), 'defs')
