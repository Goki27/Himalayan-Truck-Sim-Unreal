"""Lamp and exhaust sockets of a rigged vehicle, and the shared 'Lamps' material (Blender, headless): used by rig_vehicle.py emit() and by add_sockets.py.

The traffic and exhaust-smoke systems attach to sockets with fixed names:
  Light_Head_L / Light_Head_R, Light_Tail_L / Light_Tail_R, Indicator_FL / FR / RL / RR, Exhaust        (L = the vehicle's left = +Y in Blender)
A socket is the centre of the lamp faces when the model has lamp materials (by name: head / tail / brake / indicator / amber / orange / blinker), a box estimate from the body otherwise (listed as `estimated`).
Written next to the FBX as <Name>_sockets.json: {"Light_Head_L": [x, y, z], ...} in cm in the space the engine gives the imported Body (x forward, y = -Blender y, z up); the importer adds them to the Body meshes.
The lamp lenses of the Body meshes are moved into one material named 'Lamps' (a 4-swatch texture: head, tail, amber, clear) so the engine can make it emissive by night and dull by day.
"""
import numpy as np
import bpy

NAMES = ('Light_Head_L', 'Light_Head_R', 'Light_Tail_L', 'Light_Tail_R', 'Indicator_FL', 'Indicator_FR', 'Indicator_RL', 'Indicator_RR', 'Exhaust')
SWATCH = {'head': (0.97, 0.94, 0.8), 'tail': (0.78, 0.04, 0.03), 'amber': (0.98, 0.55, 0.05), 'clear': (0.9, 0.92, 0.88)}
ORDER = ('head', 'tail', 'amber', 'clear')


def lamp_kind(name):
    """'head' | 'tail' | 'amber' | 'clear' | None from the original material name."""
    n = name.lower()
    if n.startswith('socket_'): return None
    if any(t in n for t in ('indicator', 'blinker', 'amber', 'turnsignal', 'turn_signal')): return 'amber'
    if any(t in n for t in ('tail', 'brake', 'rearlam', 'rear_lam', 'stoplight')): return 'tail'
    if any(t in n for t in ('headlight', 'headlamp', 'head_lamp', 'lamp_head', 'foglamp', 'fog_lamp')): return 'head'
    if n in ('lamp_lens', 'reflector'): return 'clear' if n == 'lamp_lens' else None
    if 'orange' in n and ('glass' in n or 'lamp' in n or 'light' in n): return 'amber'
    if 'red' in n and ('glass' in n or 'lamp' in n or 'light' in n): return 'tail'
    return None


def _pair(c, x_front, cx, side):
    """Mean of the lamp face centres on one end (front: x > cx) and one side (+1 left = +y); None when there are none."""
    if c is None or not len(c): return None
    m = ((c[:, 0] > cx) if x_front else (c[:, 0] < cx)) & ((c[:, 1] > 0) if side > 0 else (c[:, 1] < 0))
    return c[m].mean(0) if m.any() else None


def compute(by_kind, marker, lo, hi, half_width):
    """by_kind: {'head'|'tail'|'amber'|'clear': (N, 3) face centres}; marker: {'Exhaust': (3,)} or {}; lo, hi: the body bounds; half_width: the body half width without mirrors (m).
    -> ({name: (x, y, z) Blender metres}, [names that are estimates])."""
    cx = (lo[0] + hi[0]) / 2; L = hi[0] - lo[0]; H = hi[2]
    z_head = float(np.clip(0.42 * H, 0.55, 1.15)); z_tail = float(np.clip(0.42 * H, 0.55, 1.05))
    head = by_kind.get('head') if by_kind.get('head') is not None else np.zeros((0, 3))
    if by_kind.get('clear') is not None and len(by_kind['clear']): head = np.vstack([head, by_kind['clear']])
    est = {
        'Light_Head_L': (hi[0] - 0.02 * L, 0.62 * half_width, z_head), 'Light_Head_R': (hi[0] - 0.02 * L, -0.62 * half_width, z_head),
        'Light_Tail_L': (lo[0] + 0.02 * L, 0.7 * half_width, z_tail), 'Light_Tail_R': (lo[0] + 0.02 * L, -0.7 * half_width, z_tail),
        'Indicator_FL': (hi[0] - 0.02 * L, 0.82 * half_width, z_head - 0.1), 'Indicator_FR': (hi[0] - 0.02 * L, -0.82 * half_width, z_head - 0.1),
        'Indicator_RL': (lo[0] + 0.02 * L, 0.85 * half_width, z_tail + 0.15), 'Indicator_RR': (lo[0] + 0.02 * L, -0.85 * half_width, z_tail + 0.15),
        'Exhaust': (lo[0] + 0.06 * L, -0.55 * half_width, 0.3)}
    found = {'Light_Head_L': _pair(head, True, cx, 1), 'Light_Head_R': _pair(head, True, cx, -1), 'Light_Tail_L': _pair(by_kind.get('tail'), False, cx, 1), 'Light_Tail_R': _pair(by_kind.get('tail'), False, cx, -1),
             'Indicator_FL': _pair(by_kind.get('amber'), True, cx, 1), 'Indicator_FR': _pair(by_kind.get('amber'), True, cx, -1),
             'Indicator_RL': _pair(by_kind.get('amber'), False, cx, 1), 'Indicator_RR': _pair(by_kind.get('amber'), False, cx, -1)}
    out, estimated = {}, []
    for n in NAMES:
        p = marker.get(n) if marker.get(n) is not None else (found.get(n) if n != 'Exhaust' else None)
        if p is None:                                                    # one side missing: the other side mirrored; nothing found: the estimate
            other = found.get(n[:-1] + ('R' if n.endswith('L') else 'L')) if n != 'Exhaust' else None
            if other is not None: p = np.array([other[0], -other[1], other[2]])
        if p is None: p = np.array(est[n]); estimated.append(n)
        out[n] = tuple(float(v) for v in p)
    return out, estimated


def to_engine_cm(sockets):
    """Blender metres (x forward, +y left) -> the space of the imported Body in the engine: cm, y mirrored."""
    return {k: [round(v[0] * 100, 2), round(-v[1] * 100, 2), round(v[2] * 100, 2)] for k, v in sockets.items()}


def lamps_material():
    m = bpy.data.materials.get('Lamps')
    if m: return m
    img = bpy.data.images.new('lamps_swatch', 64, 16, alpha=False)
    px = np.ones((16, 64, 4), np.float32)
    for k, kind in enumerate(ORDER): px[:, k * 16:(k + 1) * 16, :3] = SWATCH[kind]
    img.pixels.foreach_set(px.reshape(-1))
    m = bpy.data.materials.new('Lamps'); m.use_nodes = True; nt = m.node_tree; b = nt.nodes['Principled BSDF']
    t = nt.nodes.new('ShaderNodeTexImage'); t.image = img; t.interpolation = 'Closest'; nt.links.new(t.outputs['Color'], b.inputs['Base Color'])
    b.inputs['Roughness'].default_value = 0.15
    m.diffuse_color = (0.9, 0.9, 0.8, 1); m['hts_lamps'] = True
    return m


def merge_lamps(o):
    """Move every lamp face of the mesh object o (by the kind of its material name) into the 'Lamps' material with the UV on the swatch of its kind; returns the number of faces moved."""
    me = o.data; lm = lamps_material()
    if lm.name not in [m.name for m in me.materials if m]: me.materials.append(lm)
    li = [m.name if m else '' for m in me.materials].index('Lamps')
    kinds = [lamp_kind(m.name) if m else None for m in me.materials]
    uv = me.uv_layers.active
    n = 0
    for p in me.polygons:
        k = kinds[p.material_index] if p.material_index < len(kinds) else None
        if k is None or p.material_index == li: continue
        p.material_index = li; n += 1
        u = (ORDER.index(k) + 0.5) / 4
        if uv:
            for l in p.loop_indices: uv.data[l].uv = (u, 0.5)
    return n
