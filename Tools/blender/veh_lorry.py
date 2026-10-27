"""Indian 6-wheel rigid lorry (open body with truck art, or closed box), modelled in detail: forward-control cab with doors, grille, lamps, mirrors, wipers, interior; ladder chassis with leaf springs,
axles, differential, driveshaft, tanks, exhaust; wooden deck planks, stake pockets, tail gate, rope hooks, reflective tape. 9.0 x 2.5 m, front axle x +2.7, twin rear axle x -2.7.
Part of Tools/blender/model_indian_vehicles.py; helpers in vkit.py. No maker name, no plate text.
"""
import math
import numpy as np
import bpy
from vkit import *


def truck_art(path):
    """A truck-art panel (1024 x 256): border bands, a row of diamonds and rosettes in red / yellow / green / blue on orange. Saved as PNG, returned as an image."""
    W, H = 1024, 256
    x, y = np.meshgrid(np.arange(W), np.arange(H))
    img = np.zeros((H, W, 3), np.float32)
    red, yel, grn, blu, org, wht, dk = (0.72, 0.08, 0.06), (0.95, 0.75, 0.08), (0.05, 0.45, 0.2), (0.08, 0.2, 0.6), (0.9, 0.45, 0.08), (0.92, 0.9, 0.8), (0.05, 0.05, 0.05)
    img[:] = org
    yy = np.minimum(y, H - 1 - y)
    for lo, hi, c in ((0, 14, yel), (14, 26, red), (26, 34, wht), (34, 46, grn), (46, 52, dk)): img[(yy >= lo) & (yy < hi)] = c
    cx = (x % 128) - 64; cy = y - H / 2
    d = np.abs(cx) + np.abs(cy)
    mid = yy > 52
    for r, c in ((60, red), (44, yel), (28, blu), (12, wht)): img[mid & (d < r)] = c
    rr0 = np.hypot(((x + 64) % 128) - 64, cy); an0 = np.arctan2(cy, ((x + 64) % 128) - 64)
    petal = rr0 < 34 * (0.72 + 0.28 * np.cos(8 * an0))
    sel = mid & petal & (np.abs(((x + 64) % 128) - 64) > 0)
    img[sel & (d >= 60) & ((x % 128) < 12) | sel & (d >= 60) & ((x % 128) > 116)] = grn
    img[mid & (rr0 < 14) & (d >= 60)] = yel
    rng = np.random.default_rng(7)
    img *= (0.9 + 0.1 * rng.random((H, W, 1)))                                                          # paint grain
    px = np.ones((H, W, 4), np.float32); px[:, :, :3] = img
    im = bpy.data.images.new('truck_art', W, H, alpha=False)
    im.pixels.foreach_set(px[::-1].reshape(-1)); im.filepath_raw = path; im.file_format = 'PNG'; im.save()
    return bpy.data.images.load(path)


def lorry(kind, tmp):
    art = material('LorryArt', (0.9, 0.45, 0.08), 0.65, 0.0, image=truck_art(tmp + '/truck_art.png'))
    paint = material('CabPaint', (0.62, 0.07, 0.05), 0.42, 0.1, 'paint'); yellow = material('Trim_Yellow', (0.93, 0.72, 0.08), 0.5, 0.0, 'paint')
    chrome = material('Chrome', (0.75, 0.77, 0.8), 0.25, 0.9, 'steel'); steel = material('Steel', (0.5, 0.52, 0.55), 0.5, 0.7, 'steel')
    chas = material('Chassis', (0.06, 0.06, 0.065), 0.75, 0.5, 'steel'); rubber = material('Rubber_Black', (0.03, 0.03, 0.035), 0.9, 0.0, 'rubber')
    glass = material('Glass_Cab', (0, 0, 0), 0.08, 0.0, 'none'); dark = material('Plastic_Dark', (0.07, 0.07, 0.08), 0.7, 0.0, 'rubber')
    lens = material('Lamp_Lens', (0.9, 0.92, 0.88), 0.1, 0.0, 'none'); head = material('Lamp_Head', (0.97, 0.94, 0.8), 0.2, 0.0, 'none'); tail = material('Lamp_Tail', (0.78, 0.04, 0.03), 0.3, 0.0, 'none')
    amber = material('Lamp_Amber', (0.98, 0.55, 0.05), 0.3, 0.0, 'none'); refl = material('Reflector', (0.8, 0.8, 0.8), 0.15, 0.9, 'steel')
    seatf = material('Seat_Fabric', (0.16, 0.12, 0.1), 0.95, 0.0, 'fabric'); wood = material('Deck_Wood', (0.42, 0.28, 0.14), 0.9, 0.0, 'wood'); boxp = material('BoxPaint', (0.86, 0.86, 0.82), 0.5, 0.1, 'paint')
    redt = material('Tape_Red', (0.75, 0.05, 0.05), 0.4, 0.0, 'none'); whtt = material('Tape_White', (0.9, 0.9, 0.88), 0.4, 0.0, 'none')
    R, ww = 0.52, 0.29
    wheels = [hub_wheel('Tyre_FL', 2.7, 0.98, R, R, ww), hub_wheel('Tyre_FR', 2.7, -0.98, R, R, ww),
              hub_wheel('Tyre_RL', -2.7, 0.88, R, R, ww, twin=0.34), hub_wheel('Tyre_RR', -2.7, -0.88, R, R, ww, twin=0.34)]
    cab = VMesh('cab', 2); det = VMesh('details', 2); ch = VMesh('chassis', 2); cg = VMesh('cargo', 2); inn = VMesh('interior', 1)

    # ---------------------------------------------------------------- cab shell, windscreen, doors
    prof = [(2.0, 0.95), (3.95, 0.95), (4.0, 1.05), (4.0, 2.05), (3.9, 2.12), (3.76, 2.75), (3.6, 2.88), (2.1, 2.88), (2.0, 2.75)]
    cab.prism(prof, -1.15, 1.15, paint, 0.07, 4)
    cab_obj = cab.to_object('cab'); cut_arches(cab_obj, wheels[:2], 0.08)
    for s in (-1, 1):                                                                                      # arch lips: a ring half in the wall round each front wheel
        arch_lip(det, 2.7, s * 1.17, R, R + 0.08, 0.08, dark, 6, 174, 0.05)
    slanted_plate(det, (3.9, 2.12), (3.76, 2.75), -1.0, 1.0, 0.014, glass, 1)                              # windscreen glass
    for yv in (-1.03, 1.03): slanted_plate(det, (3.905, 2.1), (3.755, 2.77), yv - 0.03, yv + 0.03, 0.03, dark, 1)   # screen pillars
    slanted_plate(det, (3.912, 2.1), (3.898, 2.15), -1.03, 1.03, 0.03, dark, 1); slanted_plate(det, (3.768, 2.74), (3.752, 2.78), -1.03, 1.03, 0.03, dark, 1)
    for s in (-1, 1):
        wx = 3.55 + s * 0.0
        det.tube((3.84, s * 0.55, 2.2), (3.8, s * 0.2 if s > 0 else s * 0.2, 2.55), 0.008, dark, 6)         # wiper arms
        det.box((3.79, s * 0.35, 2.52), (0.012, 0.62, 0.02), dark, 0.004, 1)                              # wiper blades
        det.box((3.62, s * 1.158, 2.27), (0.95, 0.012, 0.5), glass, 0.0)                                  # door glass
        det.box((3.62, s * 1.162, 2.55), (1.0, 0.014, 0.04), chrome, 0.006, 2); det.box((3.62, s * 1.162, 2.0), (1.0, 0.014, 0.04), chrome, 0.006, 2)     # window frame
        for x in (3.14, 4.1 - 0.46, ): det.box((x, s * 1.162, 2.27), (0.04, 0.014, 0.54), chrome, 0.006, 2)
        det.box((2.55, s * 1.158, 2.38), (0.4, 0.012, 0.36), glass, 0.0)                                  # quarter light
        for xg in (3.12, 2.35):                                                                           # door gaps
            det.box((xg, s * 1.158, 1.7), (0.012, 0.012, 1.7), chas, 0.0)
        det.box((3.62, s * 1.158, 1.0 + 0.0), (1.55, 0.012, 0.012), chas, 0.0)
        det.box((3.62, s * 1.18, 1.35), (0.12, 0.05, 0.03), chrome, 0.008, 3)                            # door handle with its pivot
        det.cyl((3.7, s * 1.175, 1.35), 0.018, 0.04, 'y', chrome, 14)
        for z in (1.25, 1.8, 2.35): det.box((2.37, s * 1.165, z), (0.05, 0.03, 0.14), steel, 0.006, 2)       # hinges
        for k in range(2):                                                                                 # steps under the door
            det.box((3.35, s * 1.22, 0.55 + k * 0.28), (0.5, 0.16, 0.035), steel, 0.008, 2)
            det.box((3.35, s * 1.22 - s * 0.05, 0.55 + k * 0.28), (0.46, 0.03, 0.02), chas, 0.0)
        det.tube((3.82, s * 1.12, 1.15), (3.82, s * 1.12, 2.4), 0.012, chrome, 10)                         # grab handle on the A pillar
        # mirrors: two-arm bracket, tilted head with glass
        det.tube((3.74, s * 1.12, 2.7), (3.78, s * 1.36, 2.55), 0.014, chrome, 8); det.tube((3.74, s * 1.12, 2.2), (3.8, s * 1.36, 2.2), 0.014, chrome, 8)
        det.box((3.8, s * 1.38, 2.38), (0.1, 0.1, 0.62), dark, 0.02, 3); det.box((3.855, s * 1.38, 2.38), (0.004, 0.08, 0.56), refl, 0.0)
        det.box((3.78, s * 1.28, 2.0), (0.08, 0.16, 0.16), dark, 0.02, 3); det.box((3.822, s * 1.28, 2.0), (0.004, 0.14, 0.14), refl, 0.0)        # the wide-angle mirror
    # front: grille frame, slats, emblem plate, lower intake, bumper, lamps, tow hooks, number plate recess
    det.box((4.01, 0, 1.62), (0.05, 1.5, 0.78), chas, 0.02, 3)
    for k in range(9): det.box((4.045, 0, 1.30 + k * 0.077), (0.03, 1.42, 0.03), chrome, 0.008, 2)
    det.box((4.05, 0, 2.0), (0.02, 0.36, 0.1), chrome, 0.01, 2)                                           # blank emblem plate
    det.box((4.03, 0, 1.12), (0.05, 1.3, 0.2), dark, 0.02, 3)
    for k in range(6): det.box((4.06, 0, 1.06 + k * 0.034), (0.02, 1.26, 0.012), chrome, 0.004, 1)
    det.box((4.1, 0, 0.82), (0.18, 2.4, 0.24), steel, 0.04, 4)                                           # bumper
    for s in (-1, 1):
        det.box((4.12, s * 1.1, 0.82), (0.12, 0.25, 0.28), steel, 0.03, 3)
        det.cyl((4.16, s * 0.5, 0.7), 0.03, 0.12, 'x', chrome, 16)                                       # tow hooks
        lamp(det, (4.0, s * 0.95, 1.55), (0.1, 0.34, 0.24), 'x', head, dark, refl, chrome)               # headlights
        lamp(det, (4.0, s * 1.06, 1.12), (0.08, 0.14, 0.12), 'x', amber, dark, refl)                    # indicators
        lamp(det, (4.0, s * 0.75, 0.82), (0.08, 0.12, 0.12), 'x', lens, dark, refl, chrome)              # fog lamps in the bumper
    det.box((4.04, 0, 1.0), (0.04, 0.52, 0.14), whtt, 0.006, 2)                                           # plate recess (blank)
    det.box((3.62, 0, 2.93), (1.0, 2.2, 0.06), paint, 0.02, 3)                                           # roof ridge
    det.box((3.97, 0, 2.62), (0.14, 2.3, 0.07), paint, 0.02, 3)                                          # sun visor
    for x in (3.5, 3.0):
        for s in (-1, 1): det.box((x, s * 0.3, 2.98), (0.35, 0.3, 0.05), dark, 0.01, 2)                  # roof vents
    for s in (-1, 0, 1): lamp(det, (3.96, s * 0.4, 2.9), (0.06, 0.16, 0.09), 'x', amber, dark, refl, sock=False)    # roof marker lamps
    for s in (-1, 1):
        det.cyl((3.6, s * 0.55, 3.08), 0.04, 0.3, 'z', chrome, 14); det.cyl((3.6, s * 0.55, 3.28), 0.09, 0.14, 'z', chrome, 18, 0.03)    # air horns
    det.box((1.99, 0, 1.9), (0.04, 1.9, 0.9), dark, 0.02, 2)                                              # back wall of the cab
    for z in (1.5, 1.9, 2.3): det.box((1.97, 0, z), (0.02, 1.7, 0.04), chas, 0.0)

    # ---------------------------------------------------------------- cab interior (visible through the glass)
    inn.box((3.2, 0, 1.0), (1.9, 2.2, 0.06), dark, 0.01, 2)                                               # floor
    inn.box((3.45, 0, 1.35), (0.7, 0.6, 0.55), chas, 0.04, 3)                                             # engine tunnel
    inn.box((3.72, 0, 1.78), (0.34, 2.0, 0.34), dark, 0.05, 4)                                           # dashboard
    inn.box((3.62, 0, 1.97), (0.2, 1.9, 0.05), dark, 0.02, 2)
    for k in range(5): inn.cyl((3.9, -0.55 + k * 0.17, 1.82), 0.045, 0.02, 'x', chrome, 20, 0.035)         # dials
    inn.torus((3.48, -0.5, 1.82), 0.19, 0.016, 'x', dark, 40, 8)            # steering wheel: the driver sits on the right (-y)
    inn.tube((3.48, -0.5, 1.82), (3.6, -0.5, 1.6), 0.02, dark, 10)
    inn.tube((3.3, -0.25, 1.3), (3.34, -0.25, 1.75), 0.012, chrome, 8); inn.dome((3.34, -0.25, 1.75), 0.03, dark, 12)         # gear lever
    for yv in (-0.55, 0.55): seat(inn, (2.75, yv, 1.0), 0.5, 0.55, 0.6, seatf, chas)
    seat(inn, (2.7, 0.0, 1.0), 0.5, 0.5, 0.6, seatf, chas)

    # ---------------------------------------------------------------- chassis
    for s in (-1, 1):
        c_channel(ch, (-4.9, s * 0.52, 0.92), (3.9, s * 0.52, 0.92), 0.27, 0.08, 0.012, chas, -s)
        for x in np.linspace(-4.7, 3.7, 22): ch.cyl((x, s * 0.52 - s * 0.01, 0.92), 0.011, 0.02, 'y', steel, 6)      # rivet / bolt row
    for x in (-4.7, -3.6, -2.7, -1.4, 0.0, 1.4, 2.0, 3.2, 3.8): ch.box((x, 0, 0.92), (0.1, 1.0, 0.2), chas, 0.01, 2)
    ch.box((2.7, 0, R), (0.16, 1.8, 0.18), chas, 0.03, 3)                                                  # front axle beam
    ch.box((-2.7, 0, R), (0.14, 1.9, 0.14), chas, 0.02, 2); ch.cyl((-2.7, 0, R), 0.24, 0.4, 'x', chas, 20, 0.2); ch.dome((-2.7, 0, R - 0.12), 0.2, chas, 20, 0.7)    # rear axle with differential
    for s in (-1, 1):
        leaf_spring(ch, 2.7, s * 0.7, 0.66, 1.4, 7, chas); leaf_spring(ch, -2.7, s * 0.46, 0.68, 1.5, 9, chas)
        ch.box((2.7, s * 0.7, 0.62), (0.2, 0.12, 0.05), chas, 0.01, 2)
        ch.tube((2.6, s * 0.55, 0.6), (2.6, s * 0.55, 0.9), 0.025, steel, 10)                              # shock absorber
        ch.cyl((2.6, s * 0.55, 0.75), 0.03, 0.25, 'z', chas, 12)
        ch.cyl((0.4, s * 0.88, 0.8), 0.27, 0.95, 'x', steel if s > 0 else chas, 24)                          # fuel tank (left) / air tanks (right)
        ch.torus((0.4 - 0.3, s * 0.88, 0.8), 0.27, 0.012, 'x', steel, 28, 6); ch.torus((0.4 + 0.3, s * 0.88, 0.8), 0.27, 0.012, 'x', steel, 28, 6)
        ch.cyl((0.1, s * 0.88, 1.08), 0.03, 0.05, 'z', chrome, 12)                                          # filler cap
        ch.box((-1.9, s * 0.95, 1.12), (1.2, 0.6, 0.04), chas, 0.01, 2)                                     # rear fender top
        for xr in (-3.3, -2.1): ch.box((xr, s * 0.95, 1.0), (0.04, 0.6, 0.25), chas, 0.01, 2)
        ch.box((-3.3, s * 1.0, 0.45), (0.03, 0.5, 0.4), rubber, 0.006, 2)                                  # mud flap
    ch.path([(2.1, 0, 0.78), (0.0, 0, 0.74), (-2.4, 0, 0.66)], 0.05, steel, 12)                           # driveshaft with joints
    for x in (2.1, -0.9, -2.4): ch.cyl((x, 0, 0.74 if x > -2 else 0.66), 0.065, 0.1, 'x', steel, 14)
    ch.box((1.75, -0.7, 0.95), (0.35, 0.3, 0.3), dark, 0.03, 3); ch.box((1.75, -0.7, 1.12), (0.37, 0.32, 0.02), steel, 0.004, 1)     # battery box
    ch.path([(2.0, -0.5, 0.95), (1.9, -1.0, 0.95), (1.9, -1.05, 3.15)], 0.055, chrome, 14)                # exhaust pipe up the back of the cab
    socket(ch, 'Exhaust', (1.9, -1.05, 3.42)); ch.cyl((1.9, -1.05, 3.28), 0.08, 0.2, 'z', chrome, 18); ch.cyl((1.9, -1.05, 1.1), 0.16, 0.7, 'z', steel, 20)       # cap and silencer
    for z in (1.4, 2.0, 2.6): ch.box((1.95, -1.05, z), (0.04, 0.12, 0.05), steel, 0.006, 1)             # exhaust clamps
    ch.box((-4.98, 0, 0.78), (0.1, 2.3, 0.2), steel, 0.025, 3)                                           # rear underrun bar
    for s in (-1, 1): ch.box((-4.9, s * 1.0, 0.78), (0.14, 0.12, 0.3), steel, 0.02, 2)
    ch.cyl((-3.8, 0.0, 0.62), 0.3, 0.26, 'y', steel, 24); ch.cyl((-3.8, 0.0, 0.62), 0.12, 0.3, 'y', steel, 20)         # spare wheel under the frame: rim, hub and the tyre round it
    ch.torus((-3.8, 0.0, 0.62), 0.33, 0.15, 'y', rubber, 40, 12)
    for x in (-4.1, -3.5): ch.tube((x, -0.45, 0.62), (x, 0.45, 0.62), 0.012, steel, 6)

    # ---------------------------------------------------------------- cargo
    if kind == 'open':
        for k in range(16): cg.box((-1.55, -1.125 + 0.15 * (k + 0.5), 1.17), (6.4, 0.145, 0.05), wood, 0.004, 1)   # floor planks
        for x in np.linspace(-4.55, 1.45, 10): cg.box((x, 0, 1.115), (0.1, 2.44, 0.06), chas, 0.01, 2)             # cross bearers
        for s in (-1, 1): cg.box((-1.55, s * 0.9, 1.14), (6.4, 0.1, 0.1), chas, 0.01, 2)
        for s in (-1, 1):
            cg.box((-1.55, s * 1.2, 1.67), (6.4, 0.05, 0.85), art, 0.008, 2)                                 # side panel with the truck art
            cg.box((-1.55, s * 1.2, 2.14), (6.5, 0.1, 0.09), yellow, 0.02, 3); cg.box((-1.55, s * 1.2, 1.22), (6.45, 0.09, 0.07), steel, 0.015, 2)
            for x in np.linspace(-4.65, 1.55, 9):                                                              # stake posts and pockets
                cg.box((x, s * 1.235, 1.68), (0.07, 0.04, 0.95), steel, 0.01, 2); cg.box((x, s * 1.255, 1.3), (0.08, 0.04, 0.12), steel, 0.008, 2)
            for x in np.linspace(-4.5, 1.4, 14): cg.tube((x, s * 1.26, 2.19), (x, s * 1.31, 2.19), 0.011, steel, 6); cg.dome((x, s * 1.31, 2.19), 0.016, steel, 8)   # rope hooks
            for k in range(8): cg.box((-4.2 + k * 0.7, s * 1.226, 1.38), (0.3, 0.008, 0.07), redt if k % 2 else whtt, 0.0)   # reflective tape
        cg.box((-4.72, 0, 1.67), (0.06, 2.44, 0.85), art, 0.008, 2); cg.box((-4.74, 0, 2.14), (0.1, 2.5, 0.09), yellow, 0.02, 3)       # tail gate
        for z in (1.4, 1.95): cg.box((-4.76, 0, z), (0.04, 2.3, 0.04), steel, 0.006, 1)
        for s in (-1, 1):
            cg.cyl((-4.76, s * 1.22, 1.35), 0.02, 0.2, 'z', steel, 12); cg.cyl((-4.76, s * 1.22, 2.0), 0.02, 0.2, 'z', steel, 12)                   # hinge pins
            cg.path([(-4.78, s * 1.2, 2.1), (-4.82, s * 1.2, 1.9), (-4.8, s * 1.2, 1.75)], 0.008, steel, 6)                                         # chains
        cg.box((1.5, 0, 1.95), (0.1, 2.45, 1.55), art, 0.01, 3)                                              # headboard over the cab roof line
        for yv in (-1.1, -0.55, 0.0, 0.55, 1.1): cg.box((1.56, yv, 2.0), (0.05, 0.06, 1.5), steel, 0.01, 2)
        for z in (1.5, 2.0, 2.65): cg.box((1.56, 0, z), (0.05, 2.45, 0.06), steel, 0.01, 2)
        for s in (-1, 1):
            lamp(cg, (-4.8, s * 1.0, 1.0), (0.07, 0.2, 0.16), '-x', tail, dark, refl, chrome)                 # tail lamps
            lamp(cg, (-4.8, s * 1.15, 1.2), (0.06, 0.1, 0.1), '-x', amber, dark, refl)
        cg.box((-4.82, 0, 1.0), (0.04, 0.52, 0.14), whtt, 0.006, 2)
    else:
        cg.box((-1.45, 0, 1.12), (6.6, 2.45, 0.1), chas, 0.015, 2)                                           # floor frame
        cg.box((-1.45, 0, 2.3), (6.6, 2.45, 2.2), boxp, 0.04, 4)                                              # the closed box
        for s in (-1, 1):
            cg.box((-1.45, s * 1.226, 1.45), (6.6, 0.02, 0.4), art, 0.004, 1)                                # art band along the lower side
            cg.box((-1.45, s * 1.226, 3.25), (6.6, 0.02, 0.12), yellow, 0.004, 1)
            for x in np.linspace(-4.5, 1.5, 11): cg.box((x, s * 1.236, 2.3), (0.06, 0.03, 2.1), steel, 0.01, 2)    # vertical ribs
            cg.box((-1.45, s * 1.24, 1.22), (6.65, 0.08, 0.1), steel, 0.015, 2); cg.box((-1.45, s * 1.24, 3.38), (6.65, 0.08, 0.08), steel, 0.015, 2)
            for k in range(8): cg.box((-4.2 + k * 0.7, s * 1.226, 1.68), (0.3, 0.008, 0.07), redt if k % 2 else whtt, 0.0)
        for x in np.linspace(-4.5, 1.5, 11): cg.box((x, 0, 3.42), (0.06, 2.4, 0.04), steel, 0.008, 1)         # roof ribs
        for s in (-1, 1):
            cg.box((-4.78, s * 0.5, 2.3), (0.04, 0.98, 2.0), boxp, 0.02, 3)                                  # rear door leaves
            for z in (1.5, 2.3, 3.1): cg.box((-4.79, s * 1.2, z), (0.05, 0.06, 0.12), steel, 0.01, 2)         # hinges
            cg.tube((-4.8, s * 0.12, 1.3), (-4.8, s * 0.12, 3.25), 0.013, steel, 8)                           # locking bars
            for z in (1.5, 3.05): cg.box((-4.81, s * 0.12, z), (0.04, 0.12, 0.05), steel, 0.008, 2)
            lamp(cg, (-4.8, s * 1.0, 1.0), (0.07, 0.2, 0.16), '-x', tail, dark, refl, chrome)
            lamp(cg, (-4.8, s * 1.15, 1.25), (0.06, 0.1, 0.1), '-x', amber, dark, refl)
        cg.box((-4.8, 0, 2.3), (0.03, 0.04, 2.0), steel, 0.004, 1)
        cg.box((-4.82, 0, 1.0), (0.04, 0.52, 0.14), whtt, 0.006, 2)
        cg.box((1.9, 0, 2.3), (0.08, 2.45, 2.2), boxp, 0.03, 3)
    parts = [cab_obj, det.to_object('details'), ch.to_object('chassis'), inn.to_object('interior'), cg.to_object('cargo')]
    return parts, wheels, 'Lorry'
