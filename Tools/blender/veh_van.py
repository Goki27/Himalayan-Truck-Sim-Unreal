"""Traveller-class minibus, modelled in detail: 5.7 x 1.95 x 2.4 m, rounded cab-forward body with a raked windscreen, framed side windows, a sliding door (left), roof carrier, steps, mirrors, lamps, grille,
bumpers, rear door, interior with three rows of seats, dashboard and wheel, chassis with springs and exhaust. Single tyres. Part of model_indian_vehicles.py; helpers in vkit.py. No maker name, no plate text.
"""
import math
import numpy as np
from vkit import *


def traveller(tmp):
    white = material('VanWhite', (0.9, 0.9, 0.88), 0.4, 0.1, 'paint'); blue = material('VanStripe', (0.1, 0.22, 0.55), 0.45, 0.1, 'paint'); glass = material('Glass_Van', (0, 0, 0), 0.08, 0.0, 'none')
    dark = material('Plastic_Dark', (0.07, 0.07, 0.08), 0.7, 0.0, 'rubber'); chrome = material('Chrome', (0.75, 0.77, 0.8), 0.25, 0.9, 'steel'); steel = material('Steel', (0.5, 0.52, 0.55), 0.5, 0.7, 'steel')
    chas = material('Chassis', (0.06, 0.06, 0.065), 0.75, 0.5, 'steel'); rubber = material('Rubber_Black', (0.03, 0.03, 0.035), 0.9, 0.0, 'rubber'); fabric = material('Seat_Fabric', (0.2, 0.2, 0.24), 0.9, 0.0, 'fabric')
    floor = material('Floor_Rubber', (0.12, 0.12, 0.13), 0.9, 0.0, 'rubber'); head = material('Lamp_Head', (0.97, 0.94, 0.8), 0.2, 0.0, 'none'); tail = material('Lamp_Tail', (0.78, 0.04, 0.03), 0.3, 0.0, 'none')
    amber = material('Lamp_Amber', (0.98, 0.55, 0.05), 0.3, 0.0, 'none'); refl = material('Reflector', (0.8, 0.8, 0.8), 0.15, 0.9, 'steel'); whtt = material('Tape_White', (0.9, 0.9, 0.88), 0.4, 0.0, 'none')
    R, ww = 0.35, 0.2
    wheels = [hub_wheel('Tyre_FL', 1.65, 0.82, R, R, ww, truck=False), hub_wheel('Tyre_FR', 1.65, -0.82, R, R, ww, truck=False), hub_wheel('Tyre_RL', -1.65, 0.82, R, R, ww, truck=False),
              hub_wheel('Tyre_RR', -1.65, -0.82, R, R, ww, truck=False)]
    sh = VMesh('shell', 2); det = VMesh('details', 2); ch = VMesh('chassis', 2); inn = VMesh('interior', 1)
    prof = [(-2.95, 0.5), (-2.95, 2.25), (-2.8, 2.42), (1.45, 2.42), (1.75, 2.32), (2.3, 1.3), (2.62, 1.2), (2.77, 1.05), (2.77, 0.55), (2.6, 0.45), (-2.8, 0.45)]
    sh.prism(prof, -0.975, 0.975, white, 0.1, 4)
    for s in (-1, 1):
        sh.box((-0.1, s * 0.98, 0.9), (5.4, 0.02, 0.1), blue, 0.008, 2); sh.box((-0.1, s * 0.98, 0.72), (5.4, 0.02, 0.03), blue, 0.004, 1)       # side stripes (part of the shell: the arches cut through)
    shell = sh.to_object('shell'); cut_arches(shell, wheels, 0.06)
    for w in wheels:
        s = 1 if w['y'] > 0 else -1
        arch_lip(det, w['x'], s * 0.99, R, R + 0.06, 0.1, dark, 6, 174, 0.035)
    for s in (-1, 1):
        for x in (-2.3, -1.3, -0.3, 0.7):
            side_window(det, x, s * 0.99, 1.72, 0.85, 0.62, s, dark, glass, 0.035, False)
        side_window(det, 1.5, s * 0.99, 1.7, 0.55, 0.6, s, dark, glass, 0.035, False)                       # front door glass
        det.box((1.2, s * 0.978, 1.25), (0.012, 0.012, 1.15), dark, 0.0)                                      # door gaps
        det.box((1.85, s * 0.978, 1.15), (0.012, 0.012, 0.9), dark, 0.0)
        det.box((1.2, s * 1.0, 1.3), (0.1, 0.03, 0.03), chrome, 0.008, 3)                                    # door handle
        for z in (1.0, 1.6): det.box((1.92, s * 0.995, z), (0.04, 0.02, 0.1), steel, 0.005, 1)
        det.box((1.2, s * 1.04, 0.5), (0.7, 0.14, 0.03), steel, 0.008, 2)                                  # step
        det.tube((2.1, s * 0.92, 1.0), (2.1, s * 0.92, 1.9), 0.012, chrome, 8)
        det.tube((1.82, s * 0.95, 2.1), (1.9, s * 1.08, 1.95), 0.012, chrome, 8); det.tube((1.82, s * 0.95, 1.55), (1.92, s * 1.08, 1.55), 0.012, chrome, 8)
        det.box((1.9, s * 1.11, 1.75), (0.08, 0.08, 0.34), dark, 0.02, 3); det.box((1.94, s * 1.11, 1.75), (0.004, 0.06, 0.3), refl, 0.0)            # mirror
        lamp(det, (2.76, s * 0.65, 0.95), (0.1, 0.34, 0.16), 'x', head, dark, refl, chrome)
        lamp(det, (2.76, s * 0.88, 0.8), (0.08, 0.1, 0.1), 'x', amber, dark, refl)
        lamp(det, (-2.94, s * 0.8, 0.95), (0.08, 0.2, 0.34), '-x', tail, dark, refl, chrome)
        lamp(det, (-2.94, s * 0.8, 0.62), (0.06, 0.12, 0.08), '-x', amber, dark, refl)
    slanted_plate(det, (1.75, 2.32), (2.3, 1.3), -0.88, 0.88, 0.012, glass, 1)
    slanted_plate(det, (1.755, 2.34), (1.74, 2.3), -0.9, 0.9, 0.03, dark, 1)
    for yv in (-0.9, 0.9): slanted_plate(det, (1.76, 2.33), (2.3, 1.3), yv - 0.02, yv + 0.02, 0.03, dark, 1)
    for s in (-1, 1): det.tube((2.28, s * 0.65, 1.35), (2.2, s * 0.15, 1.7), 0.007, dark, 6)             # wipers
    det.box((2.78, 0, 0.88), (0.04, 0.8, 0.22), dark, 0.015, 3)
    for k in range(5): det.box((2.8, 0, 0.8 + k * 0.045), (0.02, 0.76, 0.015), chrome, 0.004, 1)       # grille
    det.box((2.83, 0, 0.55), (0.14, 1.95, 0.2), dark, 0.04, 3)                                           # bumpers
    det.box((-3.0, 0, 0.55), (0.12, 1.95, 0.2), dark, 0.04, 3); det.box((2.83, 0, 0.7), (0.04, 0.5, 0.1), whtt, 0.006, 2); det.box((-3.03, 0, 0.7), (0.04, 0.5, 0.1), whtt, 0.006, 2)
    det.box((-2.96, 0, 1.9), (0.03, 1.3, 0.62), glass, 0.0); det.box((-2.97, 0, 1.9), (0.03, 1.45, 0.05), dark, 0.006, 1)           # rear door window and handle
    det.box((-2.97, 0, 1.35), (0.03, 0.2, 0.04), chrome, 0.008, 2)
    for x in (1.0, 0.0, -1.0, -2.0): det.tube((x, -0.85, 2.44), (x, 0.85, 2.44), 0.014, steel, 8)      # roof carrier
    for s in (-1, 1): det.tube((1.2, s * 0.85, 2.44), (-2.7, s * 0.85, 2.44), 0.014, steel, 8)
    det.box((0.7, 0, 2.47), (0.5, 0.5, 0.06), steel, 0.01, 2)
    # interior
    inn.box((0.0, 0, 0.48), (5.6, 1.9, 0.05), floor, 0.01, 2)
    inn.box((2.2, 0, 1.1), (0.6, 1.8, 0.4), dark, 0.04, 3)                                                # dashboard
    inn.torus((1.95, -0.45, 1.25), 0.18, 0.016, 'x', dark, 36, 8)
    for x, ys in ((1.3, (-0.5, 0.05, 0.5)), (0.3, (-0.55, -0.1, 0.55)), (-0.7, (-0.55, 0.0, 0.55)), (-1.7, (-0.55, 0.0, 0.55)), (-2.5, (-0.55, 0.0, 0.55))):
        for y in ys: seat(inn, (x, y, 0.5), 0.5, 0.5, 0.65, fabric, chas)
    # chassis
    for s in (-1, 1):
        c_channel(ch, (-2.8, s * 0.5, 0.5), (2.6, s * 0.5, 0.5), 0.15, 0.06, 0.01, chas, -s)
        leaf_spring(ch, 1.65, s * 0.65, R + 0.1, 1.0, 5, chas); leaf_spring(ch, -1.65, s * 0.65, R + 0.1, 1.1, 6, chas)
    ch.box((1.65, 0, R), (0.1, 1.5, 0.1), chas, 0.02, 2); ch.box((-1.65, 0, R), (0.1, 1.5, 0.1), chas, 0.02, 2); ch.cyl((-1.65, 0, R), 0.15, 0.25, 'x', chas, 18, 0.12)
    ch.path([(1.5, 0, 0.55), (-1.6, 0, 0.5)], 0.04, steel, 10)
    ch.cyl((-0.5, 0.6, 0.45), 0.2, 0.7, 'x', chas, 20)
    ch.path([(0.5, -0.5, 0.42), (-2.0, -0.5, 0.34), (-2.9, -0.6, 0.38)], 0.04, chrome, 12); ch.cyl((-1.2, -0.5, 0.34), 0.09, 0.5, 'x', steel, 16)
    socket(ch, 'Exhaust', (-2.93, -0.6, 0.38))
    return [shell, det.to_object('details'), ch.to_object('chassis'), inn.to_object('interior')], wheels, 'Van'
