"""Small cargo pickup of the Ace class, modelled in detail: 3.8 x 1.5 x 1.85 m, rounded cab with framed door glass, mirrors, lamps, grille, bumpers; an open bed with drop sides (hinges, latches, floor ribs, tie-down
hooks); interior with seat, dashboard and wheel; chassis with springs, axles, exhaust. Single tyres. Part of model_indian_vehicles.py; helpers in vkit.py. No maker name, no plate text.
"""
import math
import numpy as np
from vkit import *


def tempo(tmp):
    cab_p = material('TempoCab', (0.9, 0.9, 0.9), 0.4, 0.1, 'paint'); bed_p = material('TempoBed', (0.12, 0.28, 0.55), 0.45, 0.1, 'paint'); glass = material('Glass_Tempo', (0, 0, 0), 0.08, 0.0, 'none')
    dark = material('Plastic_Dark', (0.07, 0.07, 0.08), 0.7, 0.0, 'rubber'); chrome = material('Chrome', (0.75, 0.77, 0.8), 0.25, 0.9, 'steel'); steel = material('Steel', (0.5, 0.52, 0.55), 0.5, 0.7, 'steel')
    chas = material('Chassis', (0.06, 0.06, 0.065), 0.75, 0.5, 'steel'); fabric = material('Seat_Fabric', (0.25, 0.22, 0.2), 0.9, 0.0, 'fabric'); floor = material('Floor_Rubber', (0.12, 0.12, 0.13), 0.9, 0.0, 'rubber')
    head = material('Lamp_Head', (0.97, 0.94, 0.8), 0.2, 0.0, 'none'); tail = material('Lamp_Tail', (0.78, 0.04, 0.03), 0.3, 0.0, 'none'); amber = material('Lamp_Amber', (0.98, 0.55, 0.05), 0.3, 0.0, 'none')
    refl = material('Reflector', (0.8, 0.8, 0.8), 0.15, 0.9, 'steel'); whtt = material('Tape_White', (0.9, 0.9, 0.88), 0.4, 0.0, 'none'); wood = material('Deck_Wood', (0.42, 0.28, 0.14), 0.9, 0.0, 'wood')
    R, ww = 0.29, 0.15
    wheels = [hub_wheel('Tyre_FL', 1.05, 0.66, R, R, ww, truck=False), hub_wheel('Tyre_FR', 1.05, -0.66, R, R, ww, truck=False), hub_wheel('Tyre_RL', -1.05, 0.66, R, R, ww, truck=False),
              hub_wheel('Tyre_RR', -1.05, -0.66, R, R, ww, truck=False)]
    sh = VMesh('shell', 2); det = VMesh('details', 2); ch = VMesh('chassis', 2); bed = VMesh('bed', 2); inn = VMesh('interior', 1)
    cab = [(0.1, 0.5), (0.1, 1.85), (1.35, 1.85), (1.8, 1.25), (1.85, 1.0), (1.85, 0.5)]
    sh.prism(cab, -0.73, 0.73, cab_p, 0.08, 4)
    for s in (-1, 1): sh.box((0.9, s * 0.735, 0.8), (1.5, 0.015, 0.05), bed_p, 0.006, 1)
    shell = sh.to_object('shell'); cut_arches(shell, wheels, 0.05)
    for w in wheels:
        s = 1 if w['y'] > 0 else -1
        arch_lip(det, w['x'], s * 0.75, R, R + 0.05, 0.1, dark, 6, 174, 0.03)
    for s in (-1, 1):
        side_window(det, 0.85, s * 0.74, 1.5, 0.8, 0.5, s, dark, glass, 0.03, False)
        det.box((0.5, s * 0.733, 1.0), (0.012, 0.012, 1.0), dark, 0.0); det.box((1.3, s * 0.733, 1.0), (0.012, 0.012, 1.0), dark, 0.0)
        det.box((1.2, s * 0.75, 1.15), (0.1, 0.03, 0.03), chrome, 0.008, 3)
        det.tube((1.4, s * 0.68, 1.55), (1.5, s * 0.8, 1.5), 0.01, chrome, 8); det.box((1.5, s * 0.82, 1.5), (0.06, 0.06, 0.24), dark, 0.015, 3); det.box((1.535, s * 0.82, 1.5), (0.004, 0.05, 0.2), refl, 0.0)
        lamp(det, (1.84, s * 0.5, 0.82), (0.08, 0.26, 0.14), 'x', head, dark, refl, chrome); lamp(det, (1.84, s * 0.66, 0.68), (0.06, 0.08, 0.08), 'x', amber, dark, refl)
        lamp(det, (-1.93, s * 0.55, 0.78), (0.06, 0.2, 0.14), '-x', tail, dark, refl, chrome)
    slanted_plate(det, (1.36, 1.85), (1.8, 1.25), -0.62, 0.62, 0.012, glass, 1)
    for yv in (-0.62, 0.62): slanted_plate(det, (1.36, 1.85), (1.8, 1.25), yv - 0.02, yv + 0.02, 0.025, dark, 1)
    det.box((1.88, 0, 0.78), (0.04, 0.55, 0.2), dark, 0.015, 3)
    for k in range(4): det.box((1.905, 0, 0.72 + k * 0.045), (0.02, 0.5, 0.014), chrome, 0.004, 1)
    det.box((1.93, 0, 0.5), (0.14, 1.5, 0.16), dark, 0.04, 3); det.box((1.96, 0, 0.5), (0.04, 0.4, 0.1), whtt, 0.006, 2)
    det.box((0.05, 0, 1.6), (0.04, 1.3, 0.5), glass, 0.0)                                                # rear cab window
    # open bed with drop sides
    bed.box((-0.95, 0, 0.78), (1.95, 1.5, 0.06), bed_p, 0.01, 2)
    for k in range(7): bed.box((-0.95 - 0.8 + k * 0.27, 0, 0.83), (0.04, 1.4, 0.02), steel, 0.004, 1)       # floor ribs
    for s in (-1, 1):
        bed.box((-0.95, s * 0.74, 1.0), (1.95, 0.05, 0.36), bed_p, 0.012, 2); bed.box((-0.95, s * 0.74, 1.2), (1.99, 0.07, 0.04), steel, 0.01, 2)
        for x in (-1.85, -0.95, -0.05): bed.box((x, s * 0.775, 1.0), (0.05, 0.02, 0.38), steel, 0.006, 1)
        for x in (-1.7, -0.2): bed.cyl((x, s * 0.77, 1.14), 0.02, 0.05, 'y', steel, 10)                   # latches
        bed.tube((-0.5, s * 0.74, 1.22), (-0.5, s * 0.8, 1.22), 0.008, steel, 6)
    bed.box((-1.92, 0, 1.0), (0.05, 1.5, 0.36), bed_p, 0.012, 2); bed.box((-1.94, 0, 1.2), (0.06, 1.55, 0.04), steel, 0.01, 2)
    for s in (-1, 1): bed.cyl((-1.94, s * 0.7, 0.88), 0.014, 0.12, 'z', steel, 10)                       # tailgate hinges
    bed.box((-1.96, 0, 0.62), (0.08, 1.5, 0.12), dark, 0.03, 3); bed.box((-1.99, 0, 0.62), (0.04, 0.4, 0.1), whtt, 0.006, 2)
    for x in (-0.05, -1.85):
        for s in (-1, 1): bed.dome((x, s * 0.7, 0.81), 0.03, steel, 8)
    # interior
    inn.box((0.95, 0, 0.52), (1.7, 1.4, 0.05), floor, 0.01, 2)
    inn.box((1.5, 0, 1.0), (0.4, 1.4, 0.3), dark, 0.04, 3)
    inn.torus((1.35, -0.3, 1.15), 0.14, 0.013, 'x', dark, 32, 8)
    for y in (-0.3, 0.25): seat(inn, (0.55, y, 0.55), 0.46, 0.5, 0.55, fabric, chas)
    # chassis
    for s in (-1, 1):
        c_channel(ch, (-1.9, s * 0.4, 0.4), (1.8, s * 0.4, 0.4), 0.12, 0.05, 0.01, chas, -s)
        leaf_spring(ch, 1.05, s * 0.42, R + 0.1, 0.9, 4, chas); leaf_spring(ch, -1.05, s * 0.42, R + 0.1, 1.0, 5, chas)
    ch.box((1.05, 0, R), (0.08, 1.3, 0.08), chas, 0.015, 2); ch.box((-1.05, 0, R), (0.08, 1.3, 0.08), chas, 0.015, 2); ch.cyl((-1.05, 0, R), 0.12, 0.22, 'x', chas, 16, 0.1)
    ch.path([(0.9, 0, 0.45), (-1.0, 0, 0.42)], 0.035, steel, 10)
    ch.path([(0.4, -0.4, 0.36), (-1.2, -0.4, 0.3), (-1.95, -0.45, 0.34)], 0.035, chrome, 12); ch.cyl((-0.8, -0.4, 0.3), 0.08, 0.4, 'x', steel, 14)
    ch.cyl((0.0, 0.45, 0.4), 0.14, 0.5, 'x', chas, 18)
    socket(ch, 'Exhaust', (-1.97, -0.45, 0.34))
    return [shell, det.to_object('details'), ch.to_object('chassis'), bed.to_object('bed'), inn.to_object('interior')], wheels, 'Tempo'
