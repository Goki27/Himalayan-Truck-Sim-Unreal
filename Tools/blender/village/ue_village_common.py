"""Names shared by ue_import_village.py and test_ue_village.py. HTS_PROP_DIR = the folder the Blender build wrote (fbx/, textures/, manifest.json, <id>.pieces.json)."""
import json, os

SRC = os.environ['HTS_PROP_DIR'].replace('\\', '/').rstrip('/')
ID = os.path.basename(SRC)
MAN = json.load(open(SRC + '/manifest.json', encoding='utf-8'))
PIECES = json.load(open(SRC + '/' + ID + '.pieces.json', encoding='utf-8'))
FOLDER = '/Game/HimalayanTruckSim/Props/Destruct/' + ID          # where AHtsBreakableProp looks for <id>_intact and <id>_pNN
SHARED = '/Game/HimalayanTruckSim/Props/Village'                 # textures and materials every village house uses
INFRA = '/Game/HimalayanTruckSim/Infra/Textures/T_HTS_Infra_Metal_'
SURFACE, WINDOW = SHARED + '/M_HTS_VillageSurface', SHARED + '/M_HTS_VillageWindow'


def material_of(slot):
    """The material instance that a slot of the FBX gets."""
    for key in ('_Body', '_Pane'):                                # the download's own picture; its windows, lit from behind at night
        if slot.endswith(key): return FOLDER + '/MI_' + ID + key
    for key in ('Lamp_Amber', 'Lamp_White'):
        if slot.endswith(key): return SHARED + '/MI_HTS_Window_' + key[5:]
    for key in ('Plaster', 'Stone', 'Wood', 'Tin', 'Metal'):
        if slot in ('M_HTS_House_' + key, 'M_HTS_Infra_' + key): return SHARED + '/MI_HTS_House_' + key
    raise KeyError('no material is planned for the slot ' + slot)
