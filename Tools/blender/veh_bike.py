"""Indian two-wheelers, modelled in detail: a 110 cc commuter motorcycle (tubular frame, finned engine, chain, spoked wheels, fork with gaiters, tank, seat, exhaust, lamps, mirrors, stands) and a gearless
scooter (step-through shell panels, floor, leg shield, single-sided fork, small wheels). Part of model_indian_vehicles.py; helpers in vkit.py. No maker name, no plate text.
Rig convention: nose +X, left +Y, hubs at (x, 0, R); two wheels Tyre_F and Tyre_R; the wheel mesh (tyre, rim, spokes, hub, brake) is centred on its hub.
"""
import math
import numpy as np
from vkit import *


def _mats():
    M = dict(
        paint=material('BikePaint', (0.55, 0.06, 0.05), 0.35, 0.2, 'paint'), black=material('Plastic_Black', (0.04, 0.04, 0.045), 0.6, 0.0, 'rubber'), chrome=material('Chrome', (0.75, 0.77, 0.8), 0.22, 0.95, 'steel'),
        steel=material('Steel', (0.5, 0.52, 0.55), 0.5, 0.7, 'steel'), frame=material('Frame_Black', (0.05, 0.05, 0.055), 0.55, 0.5, 'steel'), engine=material('Engine_Alloy', (0.45, 0.46, 0.48), 0.5, 0.7, 'steel'),
        rubber=material('Rubber_Black', (0.03, 0.03, 0.035), 0.9, 0.0, 'rubber'), seat=material('Seat_Vinyl', (0.05, 0.05, 0.055), 0.65, 0.0, 'fabric'), glass=material('Glass_Visor', (0, 0, 0), 0.08, 0.0, 'none'),
        head=material('Lamp_Head', (0.97, 0.94, 0.8), 0.2, 0.0, 'none'), tail=material('Lamp_Tail', (0.78, 0.04, 0.03), 0.3, 0.0, 'none'), amber=material('Lamp_Amber', (0.98, 0.55, 0.05), 0.3, 0.0, 'none'),
        refl=material('Reflector', (0.8, 0.8, 0.8), 0.15, 0.9, 'steel'), whtt=material('Tape_White', (0.9, 0.9, 0.88), 0.4, 0.0, 'none'), gold=material('Chain_Gold', (0.55, 0.42, 0.12), 0.35, 0.8, 'steel'))
    return M


def bike_wheel(name, R, W, M, front=True, disc=False, q=2):
    """Spoked wheel: tyre with tread blocks, rim, 36 spokes, hub with flanges, and a brake drum (or a disc) on one side; axle along Y, centred on the origin."""
    m = VMesh(name, q)
    h = W / 2; sec = W * 0.55                                           # tyre section height
    prof = [(R - sec, -h * 0.55), (R - sec * 0.55, -h * 0.95), (R - sec * 0.18, -h * 0.85), (R * 0.995, -h * 0.5), (R, -h * 0.2), (R, h * 0.2), (R * 0.995, h * 0.5), (R - sec * 0.18, h * 0.85),
            (R - sec * 0.55, h * 0.95), (R - sec, h * 0.55)]
    m.lathe(prof, (0, 0, 0), M['rubber'], 72)
    for i in range(48):                                                  # tread blocks
        a = 2 * math.pi * (i + 0.5) / 48; ca, sa = math.cos(a), math.sin(a)
        m.box((R * ca, 0, R * sa), (0.016, W * 0.55, 0.012), M['rubber'], 0.003, 1)
    rr = R - sec
    m.lathe([(rr + 0.006, -h * 0.5), (rr - 0.005, -h * 0.42), (rr - 0.012, 0), (rr - 0.005, h * 0.42), (rr + 0.006, h * 0.5)], (0, 0, 0), M['chrome'], 72)    # the rim
    for s in (-1, 1): m.torus((0, s * h * 0.48, 0), rr + 0.002, 0.004, 'y', M['chrome'], 64, 6)
    hub_r = 0.045
    m.cyl((0, 0, 0), hub_r, W * 0.7, 'y', M['engine'], 24)
    for s in (-1, 1): m.cyl((0, s * W * 0.32, 0), hub_r * 1.5, 0.012, 'y', M['engine'], 24)
    for i in range(36):                                                  # spokes: two crossing sets from the hub flanges to the rim
        a = 2 * math.pi * i / 36; b = a + (0.5 if i % 2 else -0.5) * 0.35; s = 1 if i % 2 else -1
        m.tube((hub_r * 1.4 * math.cos(a), s * W * 0.32, hub_r * 1.4 * math.sin(a)), ((rr - 0.004) * math.cos(b), s * h * 0.12, (rr - 0.004) * math.sin(b)), 0.0016, M['chrome'], 6)
    if disc:
        m.cyl((0, W * 0.22, 0), R * 0.62, 0.004, 'y', M['steel'], 48)
        for i in range(24):
            a = 2 * math.pi * i / 24; m.cyl((R * 0.46 * math.cos(a), W * 0.22, R * 0.46 * math.sin(a)), 0.012, 0.006, 'y', M['frame'], 10)
        m.box((R * 0.62, W * 0.3, 0), (0.05, 0.03, 0.06), M['frame'], 0.008, 2)                                 # caliper
    else:
        m.cyl((0, -W * 0.34, 0), R * 0.32, 0.05, 'y', M['engine'], 32); m.cyl((0, -W * 0.38, 0), R * 0.2, 0.02, 'y', M['steel'], 24)
        m.box((0, -W * 0.34, -R * 0.3), (0.06, 0.04, 0.03), M['frame'], 0.006, 1)
    return m.to_object(name)


def _wheel_dict(mesh, x, R, W, M, front):
    o = bike_wheel(mesh, R, W, M, front, disc=front)
    return dict(mesh=mesh, x=x, y=0.0, z=R, R=R, w=W, obj=o)


def commuter(tmp):
    M = _mats(); R, W = 0.31, 0.095
    wheels = [_wheel_dict('Tyre_F', 0.64, R, W, M, True), _wheel_dict('Tyre_R', -0.63, R, W + 0.015, M, False)]
    b = VMesh('bike', 2)
    # frame: backbone, down tubes, cradle, subframe, swing arm, shocks
    fr, st = M['frame'], M['steel']
    b.path([(0.5, 0, 0.98), (0.2, 0, 0.88), (-0.15, 0, 0.8), (-0.35, 0, 0.76)], 0.022, fr, 12)
    b.path([(0.46, 0, 0.9), (0.38, 0, 0.55), (0.18, 0, 0.3), (-0.12, 0, 0.27), (-0.18, 0, 0.36)], 0.016, fr, 12)
    for s in (-1, 1):
        b.path([(-0.18, s * 0.08, 0.5), (-0.34, s * 0.11, 0.75), (-0.78, s * 0.1, 0.78), (-0.8, s * 0.07, 0.82)], 0.013, fr, 10)          # subframe
        b.path([(-0.38, s * 0.1, 0.7), (-0.7, s * 0.1, 0.75)], 0.011, fr, 8)
        b.tube((-0.17, s * 0.1, 0.37), (-0.63, s * 0.11, 0.31), 0.017, fr, 12)                                                                # swing arm
        b.tube((-0.62, s * 0.115, 0.31), (-0.64, s * 0.115, 0.31), 0.025, st, 10)
        top = (-0.4, s * 0.15, 0.7); bot = (-0.56, s * 0.12, 0.37)                                                                              # rear shock
        b.tube(bot, top, 0.012, st, 10)
        for k in range(10):
            t = (k + 0.5) / 10; c = tuple(bot[i] + (top[i] - bot[i]) * t for i in range(3)); d = Vector(top) - Vector(bot)
            b.tube(tuple(Vector(c) - d.normalized() * 0.006), tuple(Vector(c) + d.normalized() * 0.006), 0.022, M['gold'], 12)
    b.box((0.47, 0, 0.9), (0.06, 0.1, 0.16), fr, 0.01, 2)                                                                                       # head stock
    for s in (-1, 1): b.tube((0.5, s * 0.05, 1.0), (0.46, s * 0.05, 0.82), 0.02, fr, 10)
    # fork: stanchions, sliders, gaiters, bridges, fender
    for s in (-1, 1):
        b.tube((0.5, s * 0.11, 0.99), (0.585, s * 0.11, 0.62), 0.0155, M['chrome'], 14)
        b.tube((0.585, s * 0.11, 0.62), (0.64, s * 0.11, 0.31), 0.0195, st, 14)
        for k in range(8): t = k / 8; c = (0.55 + 0.03 * t, s * 0.11, 0.9 - 0.25 * t); b.tube(tuple(c), (c[0] + 0.0045, c[1], c[2] - 0.028), 0.0225, M['rubber'], 14)       # gaiter folds
    b.box((0.505, 0, 1.0), (0.07, 0.3, 0.035), fr, 0.01, 2); b.box((0.54, 0, 0.82), (0.06, 0.24, 0.03), fr, 0.01, 2)
    arch_lip(b, 0.64, 0.0, R, R + 0.03, 0.14, M['paint'], 20, 160, 0.012)                                                                       # front fender
    for s in (-1, 1): b.tube((0.64, s * 0.075, R + 0.04), (0.6, s * 0.09, 0.6), 0.008, st, 8)
    # handlebar, grips, levers, controls, speedo, mirrors
    b.path([(0.5, -0.36, 1.07), (0.52, -0.2, 1.06), (0.5, 0, 1.04), (0.52, 0.2, 1.06), (0.5, 0.36, 1.07)], 0.0115, M['chrome'], 12)
    for s in (-1, 1):
        b.cyl((0.5, s * 0.33, 1.07), 0.0175, 0.12, 'y', M['rubber'], 16); b.box((0.52, s * 0.3, 1.1), (0.012, 0.012, 0.02), M['black'], 0.003, 1)
        b.tube((0.5, s * 0.26, 1.075), (0.64, s * 0.3, 1.08), 0.005, M['chrome'], 6); b.dome((0.645, s * 0.3, 1.08), 0.008, M['chrome'], 8)         # brake / clutch lever
        b.tube((0.52, s * 0.3, 1.09), (0.55, s * 0.3, 1.25), 0.005, M['chrome'], 6)                                                              # mirror stalk
        b.box((0.56, s * 0.3, 1.275), (0.05, 0.1, 0.06), M['black'], 0.01, 2); b.box((0.536, s * 0.3, 1.275), (0.004, 0.085, 0.045), M['refl'], 0.0)
    b.box((0.52, 0, 1.1), (0.1, 0.14, 0.08), M['black'], 0.02, 3); b.box((0.568, 0, 1.105), (0.004, 0.1, 0.05), M['glass'], 0.0)
    for k in range(3): b.cyl((0.57, -0.03 + k * 0.03, 1.105), 0.008, 0.004, 'x', M['whtt'], 10)
    # headlamp with rim, lens, reflector bowl; indicators; cowl
    b.cyl((0.6, 0, 1.0), 0.095, 0.13, 'x', M['paint'], 32, 0.08)
    b.cyl((0.665, 0, 1.0), 0.082, 0.02, 'x', M['refl'], 32, 0.05); b.cyl((0.678, 0, 1.0), 0.078, 0.006, 'x', M['head'], 32)
    b.torus((0.675, 0, 1.0), 0.085, 0.006, 'x', M['chrome'], 40, 6)
    for s in (-1, 1):
        b.tube((0.6, s * 0.085, 0.95), (0.6, s * 0.17, 0.9), 0.006, st, 6); b.dome((0.6, s * 0.18, 0.9), 0.025, M['amber'], 12, 0.9)
        b.tube((-0.78, s * 0.08, 0.76), (-0.8, s * 0.17, 0.74), 0.006, st, 6); b.dome((-0.8, s * 0.18, 0.74), 0.022, M['amber'], 12, 0.9)
    # tank, seat, side covers, rear carrier, tail lamp, plate holder
    tank = [(0.38, 0.9), (0.32, 1.0), (0.1, 1.04), (-0.08, 0.97), (-0.1, 0.88), (0.1, 0.8), (0.34, 0.82)]
    b.prism(smooth(tank, 3), -0.14, 0.14, M['paint'], 0.045, 4)
    b.box((0.16, 0, 1.06), (0.1, 0.1, 0.012), M['black'], 0.004, 1); b.cyl((0.16, 0, 1.075), 0.035, 0.02, 'z', M['chrome'], 20)                   # filler cap
    for s in (-1, 1): b.box((0.14, s * 0.142, 0.93), (0.2, 0.01, 0.07), M['whtt'], 0.004, 1)                                                      # tank badge strip (blank)
    seat = [(0.08, 0.84), (0.02, 0.9), (-0.3, 0.9), (-0.55, 0.88), (-0.78, 0.83), (-0.75, 0.78), (-0.1, 0.74)]
    b.prism(smooth(seat, 3), -0.14, 0.14, M['seat'], 0.03, 4)
    b.box((-0.45, 0, 0.89), (0.6, 0.2, 0.01), M['seat'], 0.003, 1)
    for s in (-1, 1):
        b.prism(smooth([(-0.1, 0.74), (-0.35, 0.74), (-0.55, 0.62), (-0.2, 0.48), (-0.05, 0.55)], 3), s * 0.135 - 0.01, s * 0.135 + 0.01, M['paint'], 0.01, 2)    # side cover
        b.path([(-0.35, s * 0.1, 0.78), (-0.62, s * 0.12, 0.92), (-0.78, s * 0.1, 0.86)], 0.008, st, 8)                                              # grab rail
    b.path([(-0.62, -0.1, 0.92), (-0.62, 0.1, 0.92)], 0.008, st, 8)
    b.box((-0.82, 0, 0.75), (0.08, 0.1, 0.06), M['black'], 0.012, 2); b.box((-0.86, 0, 0.75), (0.01, 0.07, 0.04), M['tail'], 0.0)
    b.box((-0.84, 0, 0.62), (0.012, 0.2, 0.1), M['whtt'], 0.003, 1); b.tube((-0.7, 0, 0.7), (-0.83, 0, 0.64), 0.006, st, 6)                          # plate (blank)
    arch_lip(b, -0.63, 0.0, R, R + 0.03, 0.14, M['paint'], 10, 130, 0.012)
    b.box((-0.7, 0, 0.5), (0.1, 0.18, 0.015), M['paint'], 0.004, 1)
    # engine: crankcase, cylinder with fins, head, carb, air box, covers
    eng = M['engine']
    b.box((0.02, 0, 0.38), (0.3, 0.2, 0.24), eng, 0.025, 3)
    for s in (-1, 1): b.cyl((0.03, s * 0.105, 0.38), 0.08, 0.012, 'y', eng, 32); b.cyl((0.0, s * 0.11, 0.38), 0.045, 0.008, 'y', st, 20)           # crank covers
    d = Vector((0.5, 0, 0.87)).normalized()
    for k in range(9):
        c = Vector((0.1, 0, 0.5)) + d * (0.04 + 0.018 * k); b.tube(tuple(c), tuple(c + d * 0.008), 0.072 if k < 8 else 0.06, eng, 24)           # cooling fins
    c0 = Vector((0.1, 0, 0.5)); b.tube(tuple(c0 + d * 0.03), tuple(c0 + d * 0.2), 0.052, eng, 20)
    b.box(tuple(c0 + d * 0.23), (0.1, 0.14, 0.09), eng, 0.02, 3)
    b.tube(tuple(c0 + d * 0.25 + Vector((0.0, 0, 0))), (0.22, 0, 0.7), 0.012, st, 8); b.box((0.2, 0, 0.78), (0.1, 0.07, 0.07), eng, 0.015, 2)    # carb
    b.box((-0.12, 0.0, 0.6), (0.28, 0.16, 0.2), M['black'], 0.03, 3)                                                                            # air box
    b.box((-0.1, -0.1, 0.4), (0.12, 0.07, 0.1), eng, 0.015, 2)
    # exhaust: header, silencer with shield, mount
    b.path([(0.16, -0.05, 0.43), (0.2, -0.13, 0.3), (0.1, -0.16, 0.22), (-0.3, -0.17, 0.22)], 0.017, M['chrome'], 12)
    b.cyl((-0.55, -0.17, 0.3), 0.045, 0.62, 'x', M['chrome'], 24); b.cyl((-0.86, -0.17, 0.3), 0.034, 0.03, 'x', M['black'], 18)
    b.box((-0.48, -0.17, 0.355), (0.5, 0.07, 0.025), M['steel'], 0.006, 1)
    # chain and sprockets (left), chain guard, kick starter, gear lever, brake pedal, pegs, stands
    b.cyl((-0.1, 0.12, 0.3), 0.045, 0.01, 'y', st, 24); b.cyl((-0.63, 0.12, 0.31), 0.085, 0.01, 'y', st, 36)
    b.tube((-0.1, 0.12, 0.345), (-0.63, 0.12, 0.395), 0.004, M['gold'], 6); b.tube((-0.1, 0.12, 0.255), (-0.63, 0.12, 0.225), 0.004, M['gold'], 6)
    for k in range(40): t = k / 40; b.box((-0.1 - 0.53 * t, 0.12, 0.345 + 0.05 * t), (0.012, 0.004, 0.006), M['gold'], 0.0, 1)
    b.box((-0.37, 0.13, 0.34), (0.5, 0.012, 0.045), M['black'], 0.006, 1)
    b.tube((-0.06, -0.14, 0.34), (-0.06, -0.24, 0.12), 0.01, st, 8); b.dome((-0.06, -0.24, 0.12), 0.015, M['rubber'], 8)                           # kick starter lever
    b.tube((0.03, 0.12, 0.32), (0.18, 0.2, 0.3), 0.006, st, 6)                                                                                    # gear lever
    for s in (-1, 1):
        b.tube((0.0, s * 0.12, 0.24), (0.0, s * 0.2, 0.24), 0.008, st, 8); b.cyl((0.0, s * 0.22, 0.24), 0.014, 0.05, 'y', M['rubber'], 12)        # footpegs
        b.tube((-0.4, s * 0.1, 0.6), (-0.4, s * 0.2, 0.6), 0.008, st, 8); b.cyl((-0.4, s * 0.22, 0.6), 0.012, 0.04, 'y', M['rubber'], 10)           # pillion pegs
    b.tube((0.0, -0.12, 0.3), (-0.08, -0.2, 0.19), 0.006, st, 6); b.box((-0.08, -0.22, 0.19), (0.05, 0.04, 0.012), M['rubber'], 0.003, 1)          # brake pedal
    b.path([(-0.25, -0.1, 0.22), (-0.3, 0.0, 0.07), (-0.25, 0.1, 0.22)], 0.012, st, 8)                                                            # centre stand
    b.tube((-0.15, 0.1, 0.25), (-0.2, 0.28, 0.1), 0.01, st, 8)                                                                                     # side stand
    # cables, wiring, seat stitching, knee pads, battery box, ignition, spark plug, plate bracket
    for s in (-1, 1):
        b.path([(0.5, s * 0.3, 1.06), (0.46, s * 0.2, 0.96), (0.4, s * 0.14, 0.82), (0.3, s * 0.1, 0.6)], 0.0035, M['black'], 6)
        b.box((0.12, s * 0.145, 0.95), (0.14, 0.012, 0.09), M['rubber'], 0.004, 1)
    b.path([(0.5, 0.2, 1.06), (0.6, 0.1, 0.7), (0.66, 0.0, 0.42)], 0.003, M['black'], 6)
    b.path([(0.46, 0.0, 0.88), (0.1, 0.05, 0.84), (-0.15, 0.03, 0.74), (-0.4, 0.0, 0.7)], 0.006, M['black'], 6)
    for k in range(12):
        x = 0.0 - 0.06 * k
        for s in (-1, 1): b.box((x, s * 0.138, 0.82), (0.005, 0.006, 0.07), M['frame'], 0.001, 1)
    b.box((-0.2, 0.0, 0.62), (0.16, 0.12, 0.12), M['black'], 0.02, 3); b.box((0.26, 0.0, 0.6), (0.04, 0.05, 0.05), M['chrome'], 0.008, 2)
    b.tube((0.12, 0.03, 0.62), (0.1, 0.05, 0.7), 0.006, M['black'], 6); b.cyl((0.1, 0.05, 0.72), 0.012, 0.03, 'z', M['black'], 10)
    for s in (-1, 1): b.tube((0.46, s * 0.05, 1.02), (0.52, s * 0.12, 1.1), 0.004, M['black'], 5)
    for name, p in (('Light_Head_L', (0.68, 0.04, 1.0)), ('Light_Head_R', (0.68, -0.04, 1.0)), ('Light_Tail_L', (-0.865, 0.04, 0.75)), ('Light_Tail_R', (-0.865, -0.04, 0.75)),
                    ('Indicator_FL', (0.6, 0.18, 0.9)), ('Indicator_FR', (0.6, -0.18, 0.9)), ('Indicator_RL', (-0.8, 0.18, 0.74)), ('Indicator_RR', (-0.8, -0.18, 0.74)), ('Exhaust', (-0.9, -0.17, 0.3))):
        socket(b, name, p)
    body = join([b.to_object('bike')], 'Body')
    return [body], wheels, 'TwoWheeler'


def scooter(tmp):
    M = _mats(); M['paint'] = material('ScooterPaint', (0.05, 0.28, 0.55), 0.3, 0.2, 'paint'); R, W = 0.215, 0.11
    wheels = [_wheel_dict('Tyre_F', 0.6, R, W, M, True), _wheel_dict('Tyre_R', -0.6, R, W + 0.01, M, False)]
    b = VMesh('scooter', 2); fr, st = M['frame'], M['steel']; pa = M['paint']
    # shell: leg shield + front, floor, under-seat body, tail
    b.prism(smooth([(0.5, 0.25), (0.52, 0.55), (0.46, 0.95), (0.4, 1.0), (0.3, 0.98), (0.26, 0.6), (0.24, 0.22)], 3), -0.26, 0.26, pa, 0.05, 4)                          # leg shield (front panel)
    b.box((0.0, 0, 0.27), (0.6, 0.46, 0.04), M['black'], 0.012, 2)                                                                                              # floor mat
    b.prism(smooth([(0.25, 0.2), (0.25, 0.3), (-0.05, 0.32), (-0.1, 0.5), (-0.5, 0.55), (-0.82, 0.62), (-0.88, 0.5), (-0.8, 0.3), (-0.5, 0.2)], 3), -0.2, 0.2, pa, 0.045, 4)  # body under the seat
    for s in (-1, 1): b.box((0.0, s * 0.235, 0.3), (0.6, 0.02, 0.1), pa, 0.008, 2)                                                                              # floor side skirts
    b.prism(smooth([(-0.02, 0.58), (-0.1, 0.66), (-0.55, 0.7), (-0.82, 0.66), (-0.84, 0.6), (-0.4, 0.55)], 3), -0.17, 0.17, M['seat'], 0.03, 4)                              # seat
    b.box((-0.35, 0, 0.675), (0.5, 0.14, 0.01), M['seat'], 0.003, 1)
    b.box((-0.36, 0, 0.5), (0.12, 0.2, 0.1), M['black'], 0.02, 3)
    # handlebar cowl with the headlamp and the speedo, mirrors, switches
    b.prism(smooth([(0.5, 1.0), (0.5, 1.15), (0.4, 1.2), (0.3, 1.15), (0.3, 1.0)], 3), -0.2, 0.2, pa, 0.04, 4)
    b.cyl((0.52, 0, 1.08), 0.07, 0.04, 'x', M['refl'], 28, 0.05); b.cyl((0.54, 0, 1.08), 0.066, 0.006, 'x', M['head'], 28); b.torus((0.545, 0, 1.08), 0.07, 0.005, 'x', M['chrome'], 36, 6)
    b.box((0.36, 0, 1.19), (0.12, 0.22, 0.05), M['black'], 0.02, 3); b.box((0.34, 0, 1.222), (0.1, 0.18, 0.004), M['glass'], 0.0)
    b.path([(0.4, -0.3, 1.15), (0.42, -0.1, 1.17), (0.42, 0.1, 1.17), (0.4, 0.3, 1.15)], 0.011, M['chrome'], 10)
    for s in (-1, 1):
        b.cyl((0.4, s * 0.32, 1.15), 0.0175, 0.1, 'y', M['rubber'], 14); b.tube((0.4, s * 0.25, 1.17), (0.52, s * 0.28, 1.17), 0.005, M['chrome'], 6)
        b.tube((0.38, s * 0.27, 1.16), (0.36, s * 0.3, 1.32), 0.005, M['chrome'], 6); b.box((0.35, s * 0.3, 1.345), (0.05, 0.1, 0.06), M['black'], 0.01, 2); b.box((0.325, s * 0.3, 1.345), (0.004, 0.085, 0.045), M['refl'], 0.0)
        b.dome((0.5, s * 0.2, 1.0), 0.022, M['amber'], 12, 0.9); b.dome((-0.86, s * 0.14, 0.62), 0.02, M['amber'], 12, 0.9)
    # single-sided fork, fender, steering stem
    b.tube((0.42, 0, 1.0), (0.45, 0, 0.7), 0.025, fr, 14)
    b.tube((0.5, 0.12, 0.7), (0.6, 0.12, 0.215), 0.022, st, 14); b.tube((0.5, 0.12, 0.7), (0.5, 0.0, 0.76), 0.02, fr, 12)
    arch_lip(b, 0.6, 0.0, R, R + 0.03, 0.15, pa, 15, 165, 0.012)
    b.box((0.58, -0.12, 0.215), (0.1, 0.04, 0.1), M['engine'], 0.012, 2)
    # power unit with swing arm, shock, air filter, exhaust
    b.box((-0.35, 0.1, 0.32), (0.55, 0.16, 0.22), M['engine'], 0.03, 4)
    b.cyl((-0.1, 0.0, 0.34), 0.085, 0.2, 'y', M['engine'], 28)
    b.tube((-0.45, -0.1, 0.5), (-0.5, -0.13, 0.28), 0.014, st, 10)
    for k in range(10): t = (k + 0.5) / 10; c = (-0.45 - 0.05 * t, -0.1 - 0.03 * t, 0.5 - 0.22 * t); b.cyl(c, 0.022, 0.012, 'z', M['gold'], 12)
    b.cyl((-0.65, -0.12, 0.3), 0.05, 0.5, 'x', M['chrome'], 24); b.path([(-0.2, -0.13, 0.35), (-0.3, -0.13, 0.25), (-0.4, -0.12, 0.28)], 0.016, M['chrome'], 10)
    b.box((-0.4, -0.122, 0.37), (0.4, 0.07, 0.025), M['steel'], 0.006, 1)
    # tail: lamp, plate (blank), grab handle, stand
    b.box((-0.88, 0, 0.58), (0.06, 0.2, 0.07), M['black'], 0.012, 2); b.box((-0.905, 0, 0.58), (0.01, 0.17, 0.05), M['tail'], 0.0)
    b.box((-0.9, 0, 0.45), (0.012, 0.2, 0.1), M['whtt'], 0.003, 1)
    b.path([(-0.5, -0.15, 0.71), (-0.8, -0.18, 0.74), (-0.8, 0.18, 0.74), (-0.5, 0.15, 0.71)], 0.01, st, 8)
    b.path([(-0.3, -0.1, 0.2), (-0.4, 0.0, 0.07), (-0.3, 0.1, 0.2)], 0.012, st, 8)
    b.box((0.2, 0, 0.5), (0.04, 0.16, 0.08), M['black'], 0.01, 2)                                                                                            # horn grille on the shield
    # footboard ribs, vents, chrome strips, badge plates (blank), rear shock, stitching, frame rails under the floor
    for k in range(18): b.box((0.0 - 0.28 + k * 0.032, 0, 0.295), (0.014, 0.4, 0.008), M['rubber'], 0.002, 1)
    for s in (-1, 1):
        for k in range(6): b.box((0.51, s * 0.12, 0.35 + k * 0.03), (0.01, 0.1, 0.012), M['black'], 0.002, 1)
        b.box((0.02, s * 0.245, 0.3), (0.5, 0.008, 0.012), M['chrome'], 0.002, 1)
        b.box((-0.4, s * 0.203, 0.4), (0.4, 0.008, 0.03), M['chrome'], 0.002, 1); b.box((-0.55, s * 0.205, 0.45), (0.1, 0.008, 0.07), M['whtt'], 0.002, 1)
        b.tube((-0.15, s * 0.1, 0.26), (0.3, s * 0.1, 0.26), 0.012, fr, 8)
        for k in range(10): b.box((-0.1 - 0.06 * k, s * 0.172, 0.67), (0.005, 0.006, 0.02), M['frame'], 0.001, 1)
        b.tube((-0.7, s * 0.14, 0.52), (-0.7, s * 0.14, 0.3), 0.012, st, 8)
    b.box((0.5, 0, 0.62), (0.012, 0.12, 0.05), M['whtt'], 0.002, 1); b.box((0.53, 0, 0.9), (0.012, 0.16, 0.04), M['chrome'], 0.003, 1)
    b.path([(0.4, 0.2, 1.15), (0.42, 0.15, 0.95), (0.45, 0.1, 0.78)], 0.004, M['black'], 6)
    for name, p in (('Light_Head_L', (0.55, 0.04, 1.08)), ('Light_Head_R', (0.55, -0.04, 1.08)), ('Light_Tail_L', (-0.91, 0.04, 0.58)), ('Light_Tail_R', (-0.91, -0.04, 0.58)),
                    ('Indicator_FL', (0.5, 0.2, 1.0)), ('Indicator_FR', (0.5, -0.2, 1.0)), ('Indicator_RL', (-0.86, 0.14, 0.62)), ('Indicator_RR', (-0.86, -0.14, 0.62)), ('Exhaust', (-0.92, -0.12, 0.3))):
        socket(b, name, p)
    body = join([b.to_object('scooter')], 'Body')
    return [body], wheels, 'TwoWheeler'
