"""Indian city / hill bus, modelled in detail: rounded body 10.5 x 2.5 x 3.2 m with framed sliding windows, a folding door with steps (left), destination board, roof hatches and rails, rear engine louvres and ladder,
full interior (driver cabin with wheel and dashboard, rows of seats, hand rails), chassis with springs and axles. Front axle +2.65, rear (twin) -2.65. Part of model_indian_vehicles.py; helpers in vkit.py.
No maker name, no plate text.
"""
import math
import numpy as np
from vkit import *


def bus(tmp):
    cream = material('BusUpper', (0.88, 0.86, 0.75), 0.45, 0.1, 'paint'); green = material('BusLower', (0.08, 0.38, 0.2), 0.45, 0.1, 'paint'); yellow = material('Trim_Yellow', (0.93, 0.72, 0.08), 0.5, 0.0, 'paint')
    glass = material('Glass_Bus', (0, 0, 0), 0.08, 0.0, 'none'); dark = material('Plastic_Dark', (0.07, 0.07, 0.08), 0.7, 0.0, 'rubber'); chrome = material('Chrome', (0.75, 0.77, 0.8), 0.25, 0.9, 'steel')
    steel = material('Steel', (0.5, 0.52, 0.55), 0.5, 0.7, 'steel'); chas = material('Chassis', (0.06, 0.06, 0.065), 0.75, 0.5, 'steel'); rubber = material('Rubber_Black', (0.03, 0.03, 0.035), 0.9, 0.0, 'rubber')
    board = material('Board', (0.9, 0.55, 0.1), 0.4, 0.0, 'paint'); vinyl = material('Seat_Vinyl', (0.1, 0.18, 0.3), 0.7, 0.0, 'fabric'); floor = material('Floor_Rubber', (0.12, 0.12, 0.13), 0.9, 0.0, 'rubber')
    rail = material('Handrail', (0.93, 0.72, 0.08), 0.35, 0.3, 'steel'); head = material('Lamp_Head', (0.97, 0.94, 0.8), 0.2, 0.0, 'none'); tail = material('Lamp_Tail', (0.78, 0.04, 0.03), 0.3, 0.0, 'none')
    amber = material('Lamp_Amber', (0.98, 0.55, 0.05), 0.3, 0.0, 'none'); lens = material('Lamp_Lens', (0.9, 0.92, 0.88), 0.1, 0.0, 'none'); refl = material('Reflector', (0.8, 0.8, 0.8), 0.15, 0.9, 'steel')
    whtt = material('Tape_White', (0.9, 0.9, 0.88), 0.4, 0.0, 'none')
    R, ww = 0.52, 0.29
    wheels = [hub_wheel('Tyre_FL', 2.65, 0.95, R, R, ww), hub_wheel('Tyre_FR', 2.65, -0.95, R, R, ww),
              hub_wheel('Tyre_RL', -2.65, 0.88, R, R, ww, twin=0.34), hub_wheel('Tyre_RR', -2.65, -0.88, R, R, ww, twin=0.34)]
    sh = VMesh('shell', 2); det = VMesh('details', 2); ch = VMesh('chassis', 2); inn = VMesh('interior', 1)

    # ---------------------------------------------------------------- shell with wheel arches
    prof = [(-5.3, 0.55), (-5.3, 3.0), (-5.15, 3.18), (4.6, 3.18), (4.95, 3.12), (5.12, 2.9), (5.2, 2.7), (5.2, 0.62), (5.1, 0.55)]
    sh.prism(prof, -1.25, 1.25, cream, 0.1, 4)
    for s in (-1, 1):                                                                                       # livery bands are part of the shell, so the wheel arches cut through them
        sh.box((-0.15, s * 1.262, 0.86), (10.3, 0.03, 0.62), green, 0.012, 2)
        sh.box((-0.15, s * 1.266, 1.22), (10.3, 0.03, 0.06), yellow, 0.01, 2)
        sh.box((-0.15, s * 1.262, 3.0), (10.3, 0.03, 0.06), green, 0.01, 2)
    sh.box((5.21, 0, 0.86), (0.03, 2.3, 0.62), green, 0.012, 2); sh.box((5.215, 0, 1.22), (0.03, 2.3, 0.06), yellow, 0.01, 2)
    shell = sh.to_object('shell'); cut_arches(shell, wheels, 0.09)
    for w in wheels:
        s = 1 if w['y'] > 0 else -1
        arch_lip(det, w['x'], s * 1.27, R, R + 0.09, 0.12, dark, 6, 174, 0.05)
    # side windows: sliding sashes in frames; the door is on the left (+y), front
    for s in (-1, 1):
        for x in (-4.6, -3.3, -2.0, -0.7, 0.6, 1.9, 3.2):
            if s > 0 and x > 2.4: continue
            side_window(det, x, s * 1.268, 2.2, 1.12, 0.95, s, steel, glass, 0.04, True)
    # folding door (left), steps, handrail
    dx, dz = 3.75, 1.75
    det.box((dx, 1.268, dz), (1.2, 0.01, 2.05), glass, 0.0)
    for k in range(-1, 2): det.box((dx + k * 0.6, 1.276, dz), (0.05, 0.03, 2.1), steel, 0.01, 2)
    det.box((dx, 1.276, dz + 1.03), (1.25, 0.03, 0.05), steel, 0.01, 2); det.box((dx, 1.276, dz - 1.03), (1.25, 0.03, 0.05), steel, 0.01, 2)
    det.box((dx, 1.276, dz - 0.4), (1.15, 0.02, 0.05), steel, 0.006, 1)
    for k in range(3):
        det.box((dx, 1.0 + 0.0, 0.32 + k * 0.28), (0.9 - k * 0.1, 0.4, 0.04), steel, 0.01, 2)             # steps
        det.box((dx, 1.0, 0.34 + k * 0.28), (0.85 - k * 0.1, 0.38, 0.03), dark, 0.004, 1)
    det.tube((dx - 0.55, 1.2, 0.5), (dx - 0.55, 1.2, 2.4), 0.025, rail, 12); det.tube((dx + 0.55, 1.2, 0.5), (dx + 0.55, 1.2, 2.4), 0.025, rail, 12)
    # front: windscreen (two panes with a centre post), wipers, destination board, lamps, bumper, grille, mirrors
    for yc in (-0.55, 0.55):
        slanted_plate(det, (5.2 + 0.0, 1.62), (5.12, 2.9), yc - 0.5, yc + 0.5, 0.012, glass, 1)
    det.box((5.23, 0, 2.26), (0.04, 0.06, 1.3), steel, 0.01, 2); det.box((5.22, 0, 2.93), (0.05, 2.3, 0.05), steel, 0.01, 2); det.box((5.22, 0, 1.6), (0.05, 2.3, 0.05), steel, 0.01, 2)
    det.box((5.19, 0, 3.02), (0.08, 1.7, 0.22), board, 0.015, 3); det.box((5.235, 0, 3.02), (0.004, 1.55, 0.16), glass, 0.0)    # destination board (blank)
    for s in (-1, 1):
        det.tube((5.24, s * 0.9, 1.7), (5.27, s * 0.1, 2.5), 0.01, dark, 6); det.box((5.26, s * 0.5, 2.1), (0.012, 0.8, 0.025), dark, 0.004, 1)       # wipers
        lamp(det, (5.2, s * 0.9, 0.95), (0.1, 0.34, 0.2), 'x', head, dark, refl, chrome)
        lamp(det, (5.2, s * 1.12, 1.4), (0.08, 0.14, 0.12), 'x', amber, dark, refl)
        det.tube((4.78, s * 1.27, 2.7), (4.8, s * 1.42, 2.62), 0.014, chrome, 8); det.tube((4.78, s * 1.27, 1.9), (4.82, s * 1.42, 1.9), 0.014, chrome, 8)
        det.box((4.82, s * 1.44, 2.28), (0.1, 0.1, 0.72), dark, 0.02, 3); det.box((4.87, s * 1.44, 2.28), (0.004, 0.08, 0.66), refl, 0.0)
        det.box((5.24, s * 0.5, 0.72), (0.04, 0.4, 0.2), dark, 0.01, 2)
    det.box((5.3, 0, 0.55), (0.2, 2.5, 0.22), steel, 0.04, 4)                                              # bumper
    for s in (-1, 1): det.box((5.31, s * 1.15, 0.55), (0.14, 0.2, 0.26), steel, 0.03, 3)
    det.box((5.22, 0, 0.9), (0.04, 0.9, 0.3), dark, 0.015, 3)                                              # grille
    for k in range(5): det.box((5.25, 0, 0.78 + k * 0.06), (0.025, 0.86, 0.02), chrome, 0.005, 1)
    det.box((5.25, 0, 0.4), (0.04, 0.5, 0.12), whtt, 0.006, 2)                                             # plate recess (blank)
    # roof: hatches, vent, rails
    for x in (-1.5, 1.5):
        det.box((x, 0, 3.23), (0.8, 0.8, 0.07), steel, 0.015, 3); det.box((x, 0, 3.27), (0.6, 0.6, 0.03), cream, 0.01, 2)
    for s in (-1, 1): det.box((-0.3, s * 1.0, 3.25), (9.8, 0.04, 0.08), steel, 0.01, 2)
    for x in np.linspace(-4.7, 4.1, 8): det.box((x, 0, 3.23), (0.05, 2.0, 0.05), steel, 0.01, 2)
    # rear: window, engine louvres, lamps, bumper, ladder, exhaust
    det.box((-5.31, 0, 2.2), (0.02, 1.8, 0.8), glass, 0.0); [det.box((-5.325, 0, 2.2 + dz * 0.45), (0.03, 1.9, 0.05), steel, 0.01, 2) for dz in (-1, 1)]; [det.box((-5.325, dy * 0.93, 2.2), (0.03, 0.05, 0.9), steel, 0.01, 2) for dy in (-1, 1)]
    for k in range(10): det.box((-5.31, 0, 0.95 + k * 0.07), (0.03, 1.3, 0.03), dark, 0.006, 1)             # engine louvres
    det.box((-5.31, 0, 1.3), (0.04, 1.4, 0.7), dark, 0.02, 3)
    for k in range(9): det.box((-5.33, 0, 1.0 + k * 0.07), (0.02, 1.25, 0.022), steel, 0.004, 1)
    for s in (-1, 1):
        lamp(det, (-5.3, s * 1.08, 0.95), (0.08, 0.22, 0.2), '-x', tail, dark, refl, chrome); lamp(det, (-5.3, s * 1.08, 1.3), (0.06, 0.1, 0.1), '-x', amber, dark, refl)
        det.tube((-5.3, s * 1.1, 0.8), (-5.3, s * 1.1, 3.0), 0.012, steel, 8)                               # ladder side rails
    for z in np.linspace(0.9, 2.95, 10): det.tube((-5.3, -1.1, z), (-5.3, 1.1, z), 0.01, steel, 6)
    det.box((-5.38, 0, 0.5), (0.2, 2.5, 0.22), steel, 0.04, 4); det.box((-5.34, 0, 0.4), (0.04, 0.5, 0.12), whtt, 0.006, 2)
    det.cyl((-5.2, -1.0, 0.45), 0.06, 0.5, 'x', chrome, 14); socket(det, 'Exhaust', (-5.47, -1.0, 0.45))

    # ---------------------------------------------------------------- interior
    inn.box((0.0, 0, 0.8), (10.4, 2.4, 0.06), floor, 0.01, 2)
    inn.box((4.45, -0.1, 1.1), (1.5, 2.2, 0.6), dark, 0.03, 3)                                              # driver cabin dashboard base
    inn.box((4.9, -0.5, 1.55), (0.3, 1.2, 0.3), dark, 0.05, 4)
    inn.torus((4.58, -0.55, 1.68), 0.2, 0.017, 'x', dark, 40, 8); inn.tube((4.58, -0.55, 1.68), (4.8, -0.55, 1.45), 0.02, dark, 10)           # steering wheel (right-hand drive)
    seat(inn, (4.0, -0.6, 0.8), 0.5, 0.55, 0.62, vinyl, chas)
    inn.box((3.2, 0.3, 1.6), (0.04, 1.9, 1.5), steel, 0.006, 1)                                              # cabin partition
    for k, x in enumerate((2.0, 1.2, 0.4, -0.4, -1.2, -2.0, -2.8, -3.6, -4.4)):                              # seat rows 2 + 2
        for y in (-0.95, -0.4, 0.45, 1.0):
            if x > 2.4 and y > 0: continue
            seat(inn, (x, y, 0.8), 0.48, 0.5, 0.6, vinyl, chas)
    for s in (-1, 1): inn.path([(4.6, s * 0.2, 3.0), (-5.0, s * 0.2, 3.0)], 0.014, rail, 10)                  # ceiling hand rails
    for x in np.linspace(-4.5, 3.0, 12): inn.tube((x, 0.2, 3.0), (x, 0.2, 2.75), 0.008, rail, 6); inn.tube((x, -0.2, 3.0), (x, -0.2, 2.75), 0.008, rail, 6)
    for x in (2.8, 0.0, -2.8): inn.tube((x, 0.0, 0.8), (x, 0.0, 3.0), 0.022, rail, 12)                        # stanchions
    # ---------------------------------------------------------------- chassis
    for s in (-1, 1):
        c_channel(ch, (-5.2, s * 0.55, 0.62), (4.9, s * 0.55, 0.62), 0.24, 0.08, 0.012, chas, -s)
        lorry_axle_group(ch, 2.65, R, 0.95, steel, chas, rubber)
    lorry_axle_group(ch, -2.65, R, 0.88, steel, chas, rubber, twin=True)
    for x in (-4.9, -3.0, -1.0, 1.0, 3.0, 4.7): ch.box((x, 0, 0.62), (0.1, 1.1, 0.18), chas, 0.01, 2)
    ch.path([(2.1, 0, 0.7), (0.0, 0, 0.66), (-2.4, 0, 0.62)], 0.05, steel, 12)
    for s in (-1, 1): ch.cyl((0.8, s * 0.7, 0.62), 0.25, 1.0, 'x', steel if s > 0 else chas, 24)
    ch.path([(-4.9, -0.6, 0.55), (-5.3, -1.0, 0.45)], 0.05, chrome, 12)
    return [shell, det.to_object('details'), ch.to_object('chassis'), inn.to_object('interior')], wheels, 'Bus'
