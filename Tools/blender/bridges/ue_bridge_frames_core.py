"""Shared by ue_bridge_frames.py (GUI frames) and ue_check_main.py (headless check): the Blender -> UE transform of a golden instance and the
per-mesh facts. Blender bridge frame -> UE: location (x, -y, z) x 100; rotation M_ue = S M S with S = diag(1, -1, 1) (the FBX import flips Y)."""
import math
import unreal

KIT = '/Game/HimalayanTruckSim/Bridges/Kit'
EXT = '/Game/HimalayanTruckSim/Roads/Accessories'          # env-gap's pieces reused by name (causeway post, culvert headwall)


def euler_xyz_matrix(rx, ry, rz):
    """Blender XYZ euler (radians) -> 3x3 rows (R = Rz Ry Rx)."""
    cx, sx, cy, sy, cz, sz = math.cos(rx), math.sin(rx), math.cos(ry), math.sin(ry), math.cos(rz), math.sin(rz)
    return [[cz * cy, cz * sy * sx - sz * cx, cz * sy * cx + sz * sx],
            [sz * cy, sz * sy * sx + cz * cx, sz * sy * cx - cz * sx],
            [-sy, cy * sx, cy * cx]]


def ue_rotator(rot_deg):
    """Rotator from the mirrored X and Z axes of the Blender rotation (columns 0 and 2 of S M S)."""
    R = euler_xyz_matrix(*[math.radians(a) for a in rot_deg])
    col = lambda k: (R[0][k], -R[1][k], R[2][k])
    return unreal.MathLibrary.make_rot_from_xz(unreal.Vector(*col(0)), unreal.Vector(*col(2)))


def find_mesh(name, report):
    for base in (KIT, EXT):
        p = '%s/%s' % (base, name)
        if unreal.EditorAssetLibrary.does_asset_exist(p): return unreal.EditorAssetLibrary.load_asset(p)
    report['missing'].append(name); return None


def mesh_facts_of(m):
    sms = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem) or unreal.EditorStaticMeshLibrary     # in a -run=pythonscript commandlet the subsystem is None (31 Oct)
    ns = m.get_editor_property('nanite_settings'); b = m.get_bounding_box()
    return dict(nanite=bool(ns.get_editor_property('enabled')), simple_collision=sms.get_simple_collision_count(m), convex_collision=sms.get_convex_collision_count(m),
                lods=sms.get_lod_count(m), size_m=[round((b.max.x - b.min.x) / 100.0, 3), round((b.max.y - b.min.y) / 100.0, 3), round((b.max.z - b.min.z) / 100.0, 3)],
                materials=[str(s.material_interface.get_name()) if s.material_interface else None for s in m.static_materials],
                nanite_tris=m.get_num_nanite_triangles())         # head 31 Oct: a -nullrhi build can leave no Nanite data: this must equal the source triangles
