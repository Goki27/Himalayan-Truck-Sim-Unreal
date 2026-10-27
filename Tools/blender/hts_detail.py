"""HtsDetail: modelling helpers of the toll and station kits that put real detail on a Part (hts_infra.Part): profiled roof sheets, steel sections, rings and chains, bolts and nuts, louvres, grids.
Blender scripting only (producer rule): nothing here ships or runs in the game. Units: metres, Z up. Every helper adds faces to the Part; the detail pass of Part.build() then bevels, cuts long edges and writes dirt.
"""
import math
from mathutils import Vector
import hts_infra as H
from hts_infra import C


def trap_sheet(p, x0, x1, y0, y1, z, pitch=0.25, rib_h=0.035, thick=0.0016, mat="roof", tint=None, slope=0.0):
    """Profiled (trapezoid rib) metal sheet running along x from x0 to x1, spread over y0..y1 at pan height z; ribs every `pitch`. Closed solid of `thick` m."""
    n = max(1, int(round((y1 - y0) / pitch))); pw = (y1 - y0) / n
    top = []
    for k in range(n):
        yb = y0 + k * pw
        top += [(yb, 0.0), (yb + pw * 0.30, 0.0), (yb + pw * 0.40, rib_h), (yb + pw * 0.60, rib_h), (yb + pw * 0.70, 0.0)]
    top.append((y1, 0.0))
    top = [(u, v + slope * (u - y0)) for u, v in top]                  # slope = dz/dy: an inclined sheet (the platform sheds)
    bot = [(u, v - thick) for u, v in top]
    prof = bot + list(reversed(top))                                  # counter-clockwise seen along +x: the bottom left to right, the top back
    p.sweep([(u, v) for u, v in prof], (x0, 0, z), (x1, 0, z), up=(0, 0, 1), mat=mat, tint=tint)


def i_profile(depth, fw, tw, tf):
    d = depth / 2
    return [(-fw / 2, -d), (fw / 2, -d), (fw / 2, -d + tf), (tw / 2, -d + tf), (tw / 2, d - tf), (fw / 2, d - tf), (fw / 2, d), (-fw / 2, d), (-fw / 2, d - tf), (-tw / 2, d - tf), (-tw / 2, -d + tf), (-fw / 2, -d + tf)]


def c_profile(depth, fw, tw, tf, lip=0.0):
    """Channel (open towards +u): web on the -u side."""
    d = depth / 2
    return [(0, -d), (fw, -d), (fw, -d + tf), (tw, -d + tf), (tw, d - tf), (fw, d - tf), (fw, d), (0, d)]


def ibeam(p, a, b, depth=0.3, fw=0.15, tw=0.008, tf=0.012, mat='metal', tint=None, up=(0, 0, 1)):
    p.sweep(i_profile(depth, fw, tw, tf), a, b, up=up, mat=mat, tint=tint)


def channel(p, a, b, depth=0.2, fw=0.075, tw=0.006, tf=0.008, mat='metal', tint=None, up=(0, 0, 1)):
    p.sweep(c_profile(depth, fw, tw, tf), a, b, up=up, mat=mat, tint=tint)


def angle_bar(p, a, b, leg=0.05, t=0.005, mat='metal', tint=None, up=(0, 0, 1)):
    p.sweep([(0, 0), (leg, 0), (leg, t), (t, t), (t, leg), (0, leg)], a, b, up=up, mat=mat, tint=tint)


def ring(p, c, axis, R, r, segs=16, rsegs=6, mat='metal', tint=None):
    """A torus (chain link, drum rib, lens bezel) centred at c with its hole along `axis`."""
    c = Vector(c); n = Vector(axis); n.normalize()
    u = n.cross(Vector((0, 0, 1)))
    if u.length < 1e-6: u = n.cross(Vector((1, 0, 0)))
    u.normalize(); v = n.cross(u)
    def pt(i, j):
        a = 2 * math.pi * i / segs; b = 2 * math.pi * j / rsegs
        dirv = u * math.cos(a) + v * math.sin(a)
        return tuple(c + dirv * (R + r * math.cos(b)) + n * (r * math.sin(b)))
    for i in range(segs):
        for j in range(rsegs):
            p.face([pt(i, j), pt(i + 1, j), pt(i + 1, j + 1), pt(i, j + 1)], mat, tint)


def chain(p, top, length, link_r=0.022, wire=0.0045, mat='metal', tint=None, twist=True):
    """A hanging chain: links alternate between the planes x and y."""
    top = Vector(top); step = link_r * 1.55; n = max(1, int(length / step))
    for i in range(n):
        c = top - Vector((0, 0, step * (i + 0.5)))
        ring(p, c, (0, 1, 0) if (i % 2 == 0) or not twist else (1, 0, 0), link_r * 0.78, wire, 10, 4, mat, tint)


def nut(p, pos, n=(0, 0, 1), r=0.016, h=0.014, washer=True, tint=None):
    """Hex nut with a washer, standing on a surface at pos along n."""
    n = Vector(n); n.normalize(); pos = Vector(pos); t = tint if tint is not None else C['steel']
    if washer: p.tube(pos, pos + n * 0.003, r * 1.7, 12, 'metal', t, cap_a=False)
    p.tube(pos + n * (0.003 if washer else 0.0), pos + n * (0.003 + h if washer else h), r, 6, 'metal', t, cap_a=False)


def anchor_bolts(p, cx, cy, z, half, n=(0, 0, 1), height=0.07, r=0.014):
    """Four anchor bolts with nuts at the corners of a square base plate (half = distance from the centre)."""
    for sx in (-1, 1):
        for sy in (-1, 1):
            q = (cx + sx * half, cy + sy * half, z)
            p.tube(q, (q[0], q[1], q[2] + height), r * 0.55, 6, 'metal', C['steel'], cap_a=False)
            nut(p, q, n, r, 0.014)


def louvre_x(p, x, y0, y1, z0, z1, slats=8, depth=0.03, mat='paint', tint=None, sign=1, thick=0.006):
    """Louvre slats in a window of the wall x = const (slats lean outwards to `sign`)."""
    h = (z1 - z0) / slats
    for k in range(slats):
        z = z0 + k * h
        p.obox((x + sign * depth * 0.5, (y0 + y1) / 2, z + h * 0.5), (depth * 0.5, (y1 - y0) / 2, thick), mat=mat, tint=tint, az=(0, 0, 1), ax=(1, 0, 0), ay=(0, 1, 0)) if False else None
        c = Vector((x + sign * depth * 0.5, (y0 + y1) / 2, z + h * 0.6)); tilt = math.radians(35)
        ax = Vector((math.cos(tilt), 0, -math.sin(tilt) * sign)); az = Vector((math.sin(tilt) * sign, 0, math.cos(tilt)))
        p.obox(c, (depth * 0.55, (y1 - y0) / 2, thick), ax=tuple(ax), ay=(0, 1, 0), az=tuple(az), mat=mat, tint=tint)


def louvre_y(p, y, x0, x1, z0, z1, slats=8, depth=0.03, mat='paint', tint=None, sign=1, thick=0.006):
    h = (z1 - z0) / slats
    for k in range(slats):
        z = z0 + k * h
        c = Vector(((x0 + x1) / 2, y + sign * depth * 0.5, z + h * 0.6)); tilt = math.radians(35)
        ay = Vector((0, math.cos(tilt), -math.sin(tilt) * sign)); az = Vector((0, math.sin(tilt) * sign, math.cos(tilt)))
        p.obox(c, ((x1 - x0) / 2, depth * 0.55, thick), ax=(1, 0, 0), ay=tuple(ay), az=tuple(az), mat=mat, tint=tint)


def rect_frame_y(p, cx, y, cz, w, h, fw, depth, mat='metal', tint=None, sign=1):
    """A rectangular frame (four bars) in the plane y = const around the opening centred (cx, cz); bars `fw` wide, `depth` deep (towards `sign`)."""
    yc = y + sign * depth / 2
    p.box(cx - w / 2, cx + w / 2, yc - depth / 2, yc + depth / 2, cz + h / 2 - fw, cz + h / 2, mat, tint)
    p.box(cx - w / 2, cx + w / 2, yc - depth / 2, yc + depth / 2, cz - h / 2, cz - h / 2 + fw, mat, tint)
    p.box(cx - w / 2, cx - w / 2 + fw, yc - depth / 2, yc + depth / 2, cz - h / 2 + fw, cz + h / 2 - fw, mat, tint)
    p.box(cx + w / 2 - fw, cx + w / 2, yc - depth / 2, yc + depth / 2, cz - h / 2 + fw, cz + h / 2 - fw, mat, tint)


def rect_frame_x(p, x, cy, cz, w, h, fw, depth, mat='metal', tint=None, sign=1):
    """Same in the plane x = const (w along y)."""
    xc = x + sign * depth / 2
    p.box(xc - depth / 2, xc + depth / 2, cy - w / 2, cy + w / 2, cz + h / 2 - fw, cz + h / 2, mat, tint)
    p.box(xc - depth / 2, xc + depth / 2, cy - w / 2, cy + w / 2, cz - h / 2, cz - h / 2 + fw, mat, tint)
    p.box(xc - depth / 2, xc + depth / 2, cy - w / 2, cy - w / 2 + fw, cz - h / 2 + fw, cz + h / 2 - fw, mat, tint)
    p.box(xc - depth / 2, xc + depth / 2, cy + w / 2 - fw, cy + w / 2, cz - h / 2 + fw, cz + h / 2 - fw, mat, tint)


def vertical_ribs_y(p, y, x0, x1, z0, z1, pitch, rib_w, depth, mat='paint', tint=None, sign=1):
    """Vertical ribs standing `depth` out of a wall y = const (prefab panel joints, FRP corrugation)."""
    n = max(1, int((x1 - x0) / pitch))
    for k in range(n + 1):
        x = x0 + k * (x1 - x0) / n
        yc = y + sign * depth / 2
        p.box(x - rib_w / 2, x + rib_w / 2, yc - depth / 2, yc + depth / 2, z0, z1, mat, tint)


def vertical_ribs_x(p, x, y0, y1, z0, z1, pitch, rib_w, depth, mat='paint', tint=None, sign=1):
    n = max(1, int((y1 - y0) / pitch))
    for k in range(n + 1):
        y = y0 + k * (y1 - y0) / n
        xc = x + sign * depth / 2
        p.box(xc - depth / 2, xc + depth / 2, y - rib_w / 2, y + rib_w / 2, z0, z1, mat, tint)


def mesh_grid_y(p, y, x0, x1, z0, z1, pitch, wire=0.004, mat='metal', tint=None):
    """Welded wire mesh in the plane y = const: round wires every `pitch` in both directions."""
    nx = max(1, int(round((x1 - x0) / pitch))); nz = max(1, int(round((z1 - z0) / pitch)))
    for i in range(nx + 1):
        x = x0 + i * (x1 - x0) / nx
        p.tube((x, y, z0), (x, y, z1), wire, 5, mat, tint, cap_a=False, cap_b=False)
    for j in range(nz + 1):
        z = z0 + j * (z1 - z0) / nz
        p.tube((x0, y + wire * 1.6, z), (x1, y + wire * 1.6, z), wire, 5, mat, tint, cap_a=False, cap_b=False)


def dome(p, c, r, rings=6, segs=12, mat='amber', tint=None, up=(0, 0, 1)):
    """A half sphere (beacon, cap) on the surface at c, pointing along `up`."""
    c = Vector(c); n = Vector(up); n.normalize()
    u = n.cross(Vector((1, 0, 0)))
    if u.length < 1e-6: u = n.cross(Vector((0, 1, 0)))
    u.normalize(); v = n.cross(u)
    def pt(i, j):
        el = (math.pi / 2) * j / rings; az = 2 * math.pi * i / segs
        return tuple(c + (u * math.cos(az) + v * math.sin(az)) * (r * math.cos(el)) + n * (r * math.sin(el)))
    for i in range(segs):
        for j in range(rings):
            q = [pt(i, j), pt(i + 1, j), pt(i + 1, j + 1), pt(i, j + 1)]
            if j == rings - 1: q = [q[0], q[1], q[2]]
            p.face(q, mat, tint, uvs=[(0, 0)] * len(q))


def tiled_roof_x(p, x0, x1, y_lo, y_hi, z_lo, z_hi, pitch=0.20, step=0.03, thick=0.012, mat='roof', tint=None):
    """A clay tile roof plane running along x: courses every `pitch` m up the slope from (y_lo, z_lo) to (y_hi, z_hi), each with a lip of `step` (a sawtooth section pushed along x)."""
    n = max(1, int(round((y_hi - y_lo) / pitch))); py = (y_hi - y_lo) / n; pz = (z_hi - z_lo) / n
    top = []
    for k in range(n):
        ya = y_lo + k * py; za = z_lo + k * pz
        top += [(ya, za), (ya + py * 0.92, za + pz * 0.92 + step)]
    top.append((y_hi, z_hi))
    bot = [(u, v - thick) for u, v in top]
    p.sweep(list(bot) + list(reversed(top)), (x0, 0, 0), (x1, 0, 0), up=(0, 0, 1), mat=mat, tint=tint)


def dome_grid(p, x0, x1, y0, y1, z, pitch=0.060, r=0.012, h=0.005, mat='paint', tint=None, segs=8):
    """Truncated domes of a tactile paving band: a grid of small cones standing on the surface z."""
    nx = max(1, int((x1 - x0) / pitch)); ny = max(1, int((y1 - y0) / pitch))
    for i in range(nx):
        for j in range(ny):
            cx = x0 + (i + 0.5) * (x1 - x0) / nx; cy = y0 + (j + 0.5) * (y1 - y0) / ny
            p.tube((cx, cy, z), (cx, cy, z + h), r, segs, mat, tint, cap_a=False, cap_b=True, r1=r * 0.62)


def stone_courses_y(p, y, x0, x1, z0, z1, rows, seed, depth=0.02, sign=-1, mat='stone', tint=None, gap=0.012):
    """A masonry face in the plane y = const (facing `sign`): irregular stones in `rows` courses, each a slab standing `depth` proud of a recessed mortar plane."""
    import random
    rng = random.Random(seed)
    rh = (z1 - z0) / rows
    for r in range(rows):
        x = x0 - rng.random() * 0.3
        while x < x1:
            w = 0.28 + rng.random() * 0.34
            xa = max(x0, x + gap); xb = min(x1, x + w - gap)
            if xb - xa > 0.05:
                d = depth * (0.6 + 0.8 * rng.random())
                za = z0 + r * rh + gap; zb = z0 + (r + 1) * rh - gap
                ya, yb = (y, y + sign * d) if sign > 0 else (y + sign * d, y)
                p.box(xa, xb, ya, yb, za, zb, mat, tint)
            x += w
