"""Replaces the Kumaon landscape with a fresh import of Data/Generated/kumaon_carved.r16 (run inside the editor).
Keeps roads, lights and everything else. Artist_Sculpt is recreated empty: only use this before artists sculpt.
MUST run in the GUI editor (ue_run.py), never in a commandlet: with -nullrhi the heightmap is not written (flat landscape, 2026-10-18)."""
import json, time, unreal
exec(open('D:/HimalayanTruckSim_UE/HimalayanTruckSim/Tools/kumaon/ue_load_all.py').read())
ROOT = 'D:/HimalayanTruckSim_UE/HimalayanTruckSim'
GEN = ROOT + '/Data/Generated'
t0 = time.time()
import os
R16 = GEN + '/kumaon_carved.r16'
_args = GEN + '/ue_landscape_args.json'                # optional {"r16": <file>}: the C++ generator's carved ground (Saved/HtsWorldGen/kumaon_carved_cpp.r16)
META = GEN + '/kumaon_base.json'                      # the height map's size / quad / corner (a region run names its own in the args file)
if os.path.exists(_args):
    _a = json.load(open(_args)); R16 = _a.get('r16', R16); META = _a.get('meta', META)
print('landscape heights from', R16)
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
old = [a for a in eas.get_all_level_actors() if a.get_class().get_name() in ('Landscape', 'LandscapeStreamingProxy')]
mat = None
for a in old:
    if a.get_class().get_name() == 'Landscape': mat = a.get_editor_property('landscape_material')
if mat is None:                                   # e.g. after a broken replace: fall back to the Kumaon auto material
    mat = unreal.load_asset('/Game/HimalayanTruckSim/Materials/Landscape/M_HTS_LandscapeAuto')
if unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world() is None or not unreal.SystemLibrary.is_valid(mat):
    print('WARNING: no landscape material found')
eas.destroy_actors(old)
print('removed', len(old), 'landscape actors')
meta = json.load(open(META))
q = meta['quad_m'] * 100.0; c = meta['corner_m'] * 100.0
res = unreal.HtsMapBuildLibrary.create_landscape_from_raw(R16, meta['size'], 127, 2,
    unreal.Vector(q, q, meta['zscale']), unreal.Vector(c, c, meta['actor_z_m'] * 100.0), 2, mat)
print('landscape', res, '%.0f s' % (time.time() - t0))
unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
print('saved %.0f s' % (time.time() - t0))
