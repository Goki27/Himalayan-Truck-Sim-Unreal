# Offline side-view preview of the exhaust plume (never ships; Blender's Python only): the smoke core's output of a scenario (CSV from the test harness) drives the same particle model as the
# Niagara system NS_HTS_ExhaustSmoke (spawn rate, jet speed along the pipe's direction + the truck's velocity, drag that falls from 19 to 1.1 per second in the first 0.5 s, buoyancy that dies out
# over 1.2 s, a puff that expands along the flipbook's tile widths, opacity 1 - exp(-A^2 tau) with tau from the smoke core's k) and composites the flipbook's sprites over a sky and a truck.
# It judges the CALIBRATION (how long a puff stays visible, how dense a launch looks, how far the trail reaches) without the editor; the editor drive is the final proof.
#   blender.exe -b --factory-startup --python Tools/blender/hts_smoke_preview.py -- --csv launch.csv --sheet T_HTS_Smoke_puff_a.png --json T_HTS_Smoke_puff_a.json --out preview.png --times 1.5,3,5,8,12
import argparse
import json
import math
import sys

import numpy as np


def args():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    p = argparse.ArgumentParser()
    p.add_argument("--csv", required=True)
    p.add_argument("--sheet", required=True)
    p.add_argument("--json", required=True)
    p.add_argument("--out", required=True)
    p.add_argument("--times", default="2,4,6,8")
    p.add_argument("--pipe_d", type=float, default=0.10)      # m
    p.add_argument("--stack", action="store_true")             # a vertical stack at 3.5 m instead of the side pipe
    p.add_argument("--puff_scale", type=float, default=1.0)
    p.add_argument("--tau_gain", type=float, default=1.0)
    p.add_argument("--seed", type=int, default=3)
    p.add_argument("--ppm", type=float, default=70.0)          # pixels per metre
    return p.parse_args(argv)


A = args()
rng = np.random.default_rng(A.seed)
import bpy

rows = np.genfromtxt(A.csv, delimiter=",", names=True)
info = json.load(open(A.json))
img = bpy.data.images.load(A.sheet)
W, H = img.size
sheet = np.array(img.pixels[:], dtype=np.float32).reshape(H, W, 4)[::-1]      # top row first
G, N, NF = info["grid"], info["tile_px"], info["frames"]
widths = np.array(info["tile_width_m"], dtype=np.float32)


def tile(f):
    r, c = divmod(int(f), G)
    return sheet[r * N:(r + 1) * N, c * N:(c + 1) * N]


def radius(s):
    return 0.16 + 0.89 * (1.0 - (1.0 - s) ** 2.2)


def smoothstep(a, b, x):
    t = np.clip((x - a) / (b - a), 0.0, 1.0)
    return t * t * (3 - 2 * t)


DT = 1.0 / 60.0
times = [float(t) for t in A.times.split(",")]
T_END = max(times) + 0.01
# the particles
pos = np.zeros((0, 2)); vel = np.zeros((0, 2)); age = np.zeros(0); life = np.zeros(0); tau0 = np.zeros(0); tint = np.zeros((0, 3)); scale = np.zeros(0); seedf = np.zeros(0)
spawn_acc = 0.0
truck_x = 0.0
snap = {}
dir_side = np.array([-0.85, -0.12]) / math.hypot(0.85, 0.12)
dir_stack = np.array([0.0, 1.0])
for i, row in enumerate(rows):
    t = float(row["t"])
    if t > T_END:
        break
    speed = float(row["speed"])
    truck_x += speed * DT
    # spawn
    if int(row["emit"]) and row["spawn"] > 0:
        spawn_acc += float(row["spawn"]) * DT
        n = int(spawn_acc)
        spawn_acc -= n
        for _ in range(n):
            px = truck_x + (1.6 if not A.stack else 0.75)
            pz = 0.9 if not A.stack else 3.5
            d = dir_side if not A.stack else dir_stack
            ang = math.radians(rng.normal(0, 4.0))
            c, s_ = math.cos(ang), math.sin(ang)
            dd = np.array([d[0] * c - d[1] * s_, d[0] * s_ + d[1] * c])
            v = dd * float(row["exitspeed"]) * 0.85 + np.array([speed, 0.0])
            pos = np.vstack([pos, [px, pz]]); vel = np.vstack([vel, v]); age = np.append(age, 0.0); life = np.append(life, rng.uniform(2.9, 3.5))
            tau0 = np.append(tau0, float(row["ktotal"]) * A.pipe_d); tint = np.vstack([tint, [row["tr"], row["tg"], row["tb"]]]); scale = np.append(scale, A.puff_scale * (A.pipe_d / 0.127)); seedf = np.append(seedf, rng.uniform())
    # update
    if len(age):
        k = 1.1 + 18.0 * np.exp(-age / 0.15)
        buoy = float(row["buoy"]) * np.exp(-age / 1.2)
        vel[:, 1] += buoy * DT
        vel *= np.exp(-k * DT)[:, None]
        vel += rng.normal(0, 0.35, size=vel.shape) * math.sqrt(DT)        # a little turbulence (the curl noise of the emitter)
        pos += vel * DT
        pos[:, 1] = np.maximum(pos[:, 1], 0.05)
        age += DT
        alive = age < life
        pos, vel, age, life, tau0, tint, scale, seedf = pos[alive], vel[alive], age[alive], life[alive], tau0[alive], tint[alive], scale[alive], seedf[alive]
    for tt in times:
        if abs(t - tt) < DT * 0.5 and tt not in snap:
            snap[tt] = (truck_x, pos.copy(), age.copy(), life.copy(), tau0.copy(), tint.copy(), scale.copy())

# the picture
PPM = A.ppm
CW, CH = int(26 * PPM), int(7.5 * PPM)
panels = []
for tt in times:
    if tt not in snap:
        continue
    tx, P, Ag, Lf, T0, Ti, Sc = snap[tt]
    canvas = np.zeros((CH, CW, 3), dtype=np.float32)
    yy = np.linspace(0, 1, CH)[:, None, None]
    sky = (1 - yy) * np.array([0.78, 0.86, 0.96]) + yy * np.array([0.95, 0.97, 1.0])
    canvas += sky
    ground = int(CH - 0.6 * PPM)
    canvas[ground:, :, :] = np.array([0.34, 0.34, 0.33])
    camx = tx - 17.0                                   # the camera follows the truck: the truck is on the right of the picture, the trail on the left

    def X(xm):
        return int((xm - camx) * PPM)

    def Zp(zm):
        return int(ground - zm * PPM)

    # the truck: a flatbed (cab at the front, +x)
    def rect(x0, x1, z0, z1, col):
        xa, xb, za, zb = X(x0), X(x1), Zp(z1), Zp(z0)
        canvas[max(za, 0):max(zb, 0), max(xa, 0):max(xb, 0)] = col
    rect(tx - 4.8, tx + 1.2, 1.1, 2.0, np.array([0.18, 0.4, 0.33]))
    rect(tx + 1.2, tx + 4.3, 0.9, 3.0, np.array([0.55, 0.55, 0.5]))
    rect(tx - 4.8, tx + 4.3, 0.55, 1.1, np.array([0.1, 0.1, 0.1]))
    for wx in (tx - 3.0, tx - 1.6, tx + 3.2):
        rect(wx - 0.55, wx + 0.55, 0.0, 1.1, np.array([0.05, 0.05, 0.05]))
    # the smoke, oldest first
    order = np.argsort(-Ag)
    sun = np.array([0.35, 0.55, 0.0])                    # view-space direction to the sun (right, up): the lit side is the right and the top
    wl, wr, wt = max(-sun[0], 0), max(sun[0], 0), max(sun[1], 0)
    ws = wl + wr + wt
    for idx in order:
        s = Ag[idx] / Lf[idx]
        f = min(int(s * (NF - 1) + 0.5), NF - 1)
        R = radius(s)
        mass = 1.0 - 0.55 * smoothstep(0.45, 1.0, s)
        edge = smoothstep(0.0, 0.03, s) * (1.0 - smoothstep(0.85, 1.0, s))
        tau = T0[idx] * A.tau_gain * 0.9 * (0.16 / R) ** 2 * mass * edge
        size_m = widths[f] * Sc[idx]
        sp = max(int(size_m * PPM), 2)
        if sp > 400:
            continue
        t_ = tile(f)
        ys = (np.arange(sp) * N // sp).astype(int)
        sub = t_[ys][:, ys]
        a = np.sqrt(np.clip(sub[..., 3], 0, 1))
        a = 1 - np.exp(-(sub[..., 3] ** 2) * 4.0 * tau * 0) if False else None
        Aatl = sub[..., 3]
        alpha = 1.0 - np.exp(-(Aatl * Aatl) * tau)       # the material: Opacity = 1 - exp(-A^2 tau)   (A = the sheet's alpha channel; tau already in units of the optical depth)
        # the real material multiplies by the frame's tau_peak: tau above is the physical peak of the frame, so A^2 x tau is right
        lit = (sub[..., 0] * wl + sub[..., 1] * wr + sub[..., 2] * wt) / max(ws, 1e-3)
        thin = min(1.0, tau / 2.0)
        lit = 1.0 + (lit - 1.0) * thin
        col = Ti[idx][None, None, :] * lit[..., None]
        cx, cz = X(P[idx, 0]), Zp(P[idx, 1])
        x0, z0 = cx - sp // 2, cz - sp // 2
        xa, xb, za, zb = max(x0, 0), min(x0 + sp, CW), max(z0, 0), min(z0 + sp, CH)
        if xa >= xb or za >= zb:
            continue
        sx, sz = xa - x0, za - z0
        al = alpha[sz:sz + (zb - za), sx:sx + (xb - xa), None]
        cc = col[sz:sz + (zb - za), sx:sx + (xb - xa)]
        canvas[za:zb, xa:xb] = canvas[za:zb, xa:xb] * (1 - al) + cc * al
    panels.append(canvas)

out = np.concatenate(panels, axis=0)
# a label strip per panel is left to the file name; save
im = bpy.data.images.new("preview", out.shape[1], out.shape[0], alpha=False, float_buffer=False)
im.colorspace_settings.name = "sRGB"
buf = np.concatenate([np.clip(out, 0, 1), np.ones((out.shape[0], out.shape[1], 1))], axis=2).astype(np.float32)
im.pixels.foreach_set(buf[::-1].reshape(-1))
im.filepath_raw = A.out
im.file_format = "PNG"
im.save()
print("HTSSMOKE preview", A.out, [float("%.1f" % t) for t in times], flush=True)
