# Exhaust smoke flipbooks of Himalayan Truck Sim: a procedural 3D puff of smoke, shaded with true self-shadowing, written as a flipbook sheet. Never ships (producer's rule: Blender is the one
# place Python is accepted; this runs inside Blender's Python, headless). Docs/Research/EXHAUST_SMOKE_REFERENCE.md section 8 says what a puff must look like and why;
# Docs/DRIVING.md "Exhaust smoke" says how the engine uses the sheet and its JSON.
#
#   blender.exe -b --factory-startup --python Tools/blender/hts_smoke_flipbook.py -- --out D:/.../out/smoke --name puff_a --seed 1
#
# History (Docs/DECISIONS.md D-SMK1): a Mantaflow simulation was tried first (baked, projected to column density, shaded). It gave a grainy, ball-shaped blob at the resolutions this laptop bakes
# in minutes (the noise upscale is where the grain comes from), and no way to steer the look. The puff here is built, not simulated, but from the physics that matters to the eye:
#   - the cloud expands as a turbulent puff (radius R(t)) and conserves its smoke: the density falls as (R0/R)^3 and the optical depth through the middle as (R0/R)^2;
#   - a cauliflower of lobes (sub-puffs on a shell) that roll around slowly, eroded by fractal noise that is turned up with time: ragged edges, wisps, a dissolving end;
#   - exact single-scattering light: the transmittance towards the light is the cumulative density along the light's axis (left, right, top), the view is the front-to-back sum along the camera's.
# Every frame is rendered in coordinates normalised by the cloud's radius, so a young puff fills its tile; the width of the tile in metres is in the JSON and the engine sizes the sprite with it.
# Sheet channels (linear, not sRGB): R lit from the left, G lit from the right, B lit from above (brightness 0..1 of white smoke at the reference density, the engine tints and darkens it),
# A = sqrt(tau / tau_peak) of the frame: every frame is stored at its own full strength (8 bits well used); tau_peak per frame (the optical depth of its densest pixel, in units of the optical depth
# through the middle of the freshly emitted puff: it falls as (R0/R)^2 with the expansion) is in the JSON, the engine decodes tau = A^2 x tau_peak(frame) x (the smoke core's optical depth at birth).
import argparse
import json
import math
import os
import sys

import numpy as np

TAU_MAX = 4.0


def args():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    p = argparse.ArgumentParser()
    p.add_argument("--out", required=True)
    p.add_argument("--name", default="puff_a")
    p.add_argument("--seed", type=int, default=1)
    p.add_argument("--frames", type=int, default=64)
    p.add_argument("--grid", type=int, default=8)          # tiles per side
    p.add_argument("--px", type=int, default=192)          # pixels per tile (and voxels per side of the frame's cube)
    p.add_argument("--seconds", type=float, default=3.2)   # life of the puff
    p.add_argument("--r0", type=float, default=0.16)       # m, radius of the freshly emitted puff
    p.add_argument("--r1", type=float, default=1.05)       # m, radius after the life
    p.add_argument("--lobes", type=int, default=46)        # sub-puffs of the cauliflower
    p.add_argument("--erode", type=float, default=0.85)    # strength of the fractal erosion
    p.add_argument("--ref_tau0", type=float, default=2.0)  # optical depth through the middle of the fresh puff for which the lighting is baked
    p.add_argument("--ambient", type=float, default=0.28)  # floor of the lighting maps
    p.add_argument("--tilt", type=float, default=0.30)     # share of the light that comes from the camera's side (so that the lit side shows)
    p.add_argument("--preview_only", action="store_true")
    return p.parse_args(argv)


A = args()
OUT = A.out
os.makedirs(OUT, exist_ok=True)
rng = np.random.default_rng(A.seed)
N = A.px
G = A.grid


def smoothstep(e0, e1, x):
    t = np.clip((x - e0) / (e1 - e0), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def radius(t):
    s = min(max(t / A.seconds, 0.0), 1.0)
    return A.r0 + (A.r1 - A.r0) * (1.0 - (1.0 - s) ** 2.2)


# ------------------------------------------------------------------------------------------------ the cauliflower: sub-puffs on a shell, each rolling about its own axis
class Lobes:
    def __init__(self):
        K = A.lobes
        d = rng.normal(size=(K, 3))
        d /= np.linalg.norm(d, axis=1, keepdims=True)
        d[:, 2] += 0.25                                          # a little more on the top: hot gas rolls up
        d /= np.linalg.norm(d, axis=1, keepdims=True)
        self.dir = d
        self.shell = rng.uniform(0.25, 0.82, size=K) ** 0.8
        self.size = rng.uniform(0.11, 0.26, size=K) * (1.15 - 0.45 * self.shell)
        self.weight = rng.uniform(0.6, 1.0, size=K)
        ax = rng.normal(size=(K, 3))
        self.axis = ax / np.linalg.norm(ax, axis=1, keepdims=True)
        self.omega = rng.uniform(-0.9, 0.9, size=K)              # rad/s

    def centres(self, t):
        # Rodrigues rotation of every direction about its own axis by omega t
        th = (self.omega * t)[:, None]
        k = self.axis
        v = self.dir
        c, s = np.cos(th), np.sin(th)
        rot = v * c + np.cross(k, v) * s + k * np.sum(k * v, axis=1, keepdims=True) * (1.0 - c)
        return rot * self.shell[:, None]


def interp_matrix(coords, ncells, off):
    """1D smooth interpolation weights (len(coords) x (ncells)) of a lattice that spans [-1.3, 1.3]."""
    x = (coords + 1.3) / 2.6 * ncells + off
    i0 = np.floor(x).astype(int)
    f = x - i0
    f = f * f * (3.0 - 2.0 * f)
    W = np.zeros((len(coords), ncells), dtype=np.float32)
    idx = np.arange(len(coords))
    i0m = np.mod(i0, ncells)
    W[idx, i0m] += (1.0 - f)
    W[idx, (i0m + 1) % ncells] += f
    return W


_LAT = {}


def lattice(key, f):
    if (key, f) not in _LAT:
        _LAT[(key, f)] = rng.uniform(0.0, 1.0, size=(f, f, f)).astype(np.float32)
    return _LAT[(key, f)]


def fbm(key, coords, t, freqs, drift=(0.05, 0.03, 0.22)):
    """Smooth fractal noise on the regular grid (tensor-product value noise: fast), 0..1, drifting with time."""
    out = np.zeros((N, N, N), dtype=np.float32)
    tot = 0.0
    for o, f in enumerate(freqs):
        wgt = 0.55 ** o
        base = np.array([(hash((key, o, a)) % 1000) / 10.0 for a in range(3)])
        ox, oy, oz = base + np.array(drift) * t * f * 0.35
        Wx, Wy, Wz = interp_matrix(coords, f, ox), interp_matrix(coords, f, oy), interp_matrix(coords, f, oz)
        v = np.tensordot(Wx, lattice(key, f), axes=(1, 0))
        v = np.tensordot(v, Wy, axes=(1, 1))
        v = np.tensordot(v, Wz, axes=(1, 1))
        out += wgt * v
        tot += wgt
    out /= tot
    return (out - 0.5) * 2.0 / 0.55                                         # about -1..1


def resample(d, ux, uy, uz):
    """Trilinear lookup of the grid d at the (normalised, -1.2..1.2) positions ux, uy, uz (any shape)."""
    s = (N - 1) / 2.4
    x = np.clip((ux + 1.2) * s, 0.0, N - 1.001)
    y = np.clip((uy + 1.2) * s, 0.0, N - 1.001)
    z = np.clip((uz + 1.2) * s, 0.0, N - 1.001)
    x0 = x.astype(np.int32); y0 = y.astype(np.int32); z0 = z.astype(np.int32)
    fx = x - x0; fy = y - y0; fz = z - z0
    flat = d.reshape(-1)
    base = (x0 * N + y0) * N + z0
    def g(dx, dy, dz):
        return flat[base + (dx * N + dy) * N + dz]
    c00 = g(0, 0, 0) * (1 - fx) + g(1, 0, 0) * fx
    c01 = g(0, 0, 1) * (1 - fx) + g(1, 0, 1) * fx
    c10 = g(0, 1, 0) * (1 - fx) + g(1, 1, 0) * fx
    c11 = g(0, 1, 1) * (1 - fx) + g(1, 1, 1) * fx
    c0 = c00 * (1 - fy) + c10 * fy
    c1 = c01 * (1 - fy) + c11 * fy
    return (c0 * (1 - fz) + c1 * fz).astype(np.float32)


def density(lobes, t, coords):
    s = min(max(t / A.seconds, 0.0), 1.0)
    c = lobes.centres(t)
    r = lobes.size
    gx = np.exp(-((coords[None, :] - c[:, 0:1]) ** 2) / (2.0 * r[:, None] ** 2)).astype(np.float32)
    gy = np.exp(-((coords[None, :] - c[:, 1:2]) ** 2) / (2.0 * r[:, None] ** 2)).astype(np.float32)
    gz = np.exp(-((coords[None, :] - c[:, 2:3]) ** 2) / (2.0 * r[:, None] ** 2)).astype(np.float32)
    w = lobes.weight[:, None].astype(np.float32)
    g = np.einsum("ki,kj,kl->ijl", gx * w, gy, gz, optimize=True)
    d = 1.0 - np.exp(-2.4 * g)                                                  # a soft union of the lobes: puffy billows
    X = coords[:, None, None] + np.zeros((N, N, N), dtype=np.float32)
    Y = coords[None, :, None] + np.zeros((N, N, N), dtype=np.float32)
    Z = coords[None, None, :] + np.zeros((N, N, N), dtype=np.float32)
    # two warps of the cloud by smooth noise fields: big lumps and curly fine billows (the smoke is carried by a turbulent flow), the noise phase moves with time
    for key, freqs, amp in (("w1", (2, 4), 0.20 * (0.6 + 0.8 * s)), ("w2", (6, 12), 0.085 * (0.7 + 0.6 * s))):
        wx = fbm(key + "x", coords, t, freqs)
        wy = fbm(key + "y", coords, t, freqs)
        wz = fbm(key + "z", coords, t, freqs)
        d = resample(d, X + amp * wx, Y + amp * wy, Z + amp * wz)
    rr = np.sqrt(X * X + Y * Y + Z * Z)
    env = smoothstep(1.15, 0.80, rr).astype(np.float32)
    d = smoothstep(0.18, 0.62, d) * env
    detail = fbm("det", coords, t, (10, 20, 40), drift=(0.04, 0.02, 0.16)) * 0.5 + 0.5          # ragged edges and wisps; erosion grows with the life
    thr = 0.05 + 0.50 * s ** 1.25
    d = np.maximum(d - A.erode * thr * (0.20 + 0.95 * (1.0 - np.clip(detail, 0.0, 1.0))), 0.0)
    d = d * (0.45 + 0.8 * np.clip(detail, 0.0, 1.0))
    return d.astype(np.float32)


def shade(dens, dl, kappa):
    """dens (x, y, z) 0.. -> tau-image (z up, x right), three lit maps. Camera looks along +y, the first y slice is the nearest to the camera."""
    sig = (kappa * dl)
    dtau = dens * sig                                                       # optical depth of one voxel
    cam = np.cumsum(dtau, axis=1) - dtau                                    # exclusive cumulative depth from the camera
    w = dtau * np.exp(-cam)                                                 # the weight of a voxel in the picture: the sum along y is 1 - exp(-tau)
    tau = np.sum(dtau, axis=1)                                              # (x, z)
    alpha_w = np.maximum(np.sum(w, axis=1), 1e-6)
    # transmittance towards each light along its own axis (and the camera's, for the tilt)
    left = np.cumsum(dtau, axis=0) - dtau                                   # light travelling in +x: it comes from the left
    right = np.cumsum(dtau[::-1], axis=0)[::-1] - dtau
    top = np.cumsum(dtau[:, :, ::-1], axis=2)[:, :, ::-1] - dtau            # light travelling in -z: it comes from above
    out = []
    for dep in (left, right, top):
        T = np.exp(-(1.0 - A.tilt) * dep - A.tilt * cam)
        s = np.sum(w * T, axis=1) / alpha_w                                  # the average brightness of what the pixel sees
        out.append(A.ambient + (1.0 - A.ambient) * s)
    return tau, out


def make():
    lobes = Lobes()
    coords = np.linspace(-1.2, 1.2, N).astype(np.float32)
    dl_unit = 2.4 / N
    # the optical depth through the middle of the freshly emitted puff is the unit of every optical depth in the sheet
    d0 = density(lobes, 0.0, coords)
    mid = N // 2
    colmid = float(np.sum(d0[mid - 2:mid + 3, :, mid - 2:mid + 3], axis=1).mean()) * dl_unit * A.r0
    R0 = A.r0
    tiles = []
    widths = []
    peaks = []
    for i in range(A.frames):
        t = (i + 0.5) / A.frames * A.seconds
        R = radius(t)
        d = density(lobes, t, coords)
        mass = 1.0 - 0.55 * smoothstep(0.45, 1.0, t / A.seconds)               # some of the smoke has dispersed away
        colpeak = float(np.percentile(np.sum(d, axis=1) * dl_unit * R, 99.8))
        # physical: the smoke is conserved, so its density falls with the volume (R0/R)^3 while the path grows with R: the optical depth through the middle falls as (R0/R)^2
        phys_peak = colpeak * (R0 / R) ** 3 * mass / max(colmid, 1e-9)           # in units of the optical depth through the middle of the fresh puff
        # the lighting is baked for a dense smoke (the densest column of every frame has the reference optical depth): a thin puff is lit more evenly, the engine blends towards flat
        tau, lit = shade(d, dl_unit * R, A.ref_tau0 / max(colpeak, 1e-9))
        tiles.append((tau / max(float(np.percentile(tau, 99.8)), 1e-9), lit))
        peaks.append(phys_peak)
        widths.append(2.4 * R)
        print("HTSSMOKE frame %d/%d t %.2f R %.2f m peak tau_unit %.3f" % (i + 1, A.frames, t, R, phys_peak), flush=True)
    return tiles, widths, peaks


def write(tiles, widths, peaks):
    import bpy

    sheet = np.zeros((G * N, G * N, 4), dtype=np.float32)
    for i, (tau, lit) in enumerate(tiles):
        r, c = divmod(i, G)
        # image rows: z up -> flip; columns: x right
        def img2(a):
            return a.T[::-1]
        a = np.sqrt(np.clip(img2(tau), 0.0, 1.0))
        for ch in range(3):
            sheet[r * N:(r + 1) * N, c * N:(c + 1) * N, ch] = img2(lit[ch])
        sheet[r * N:(r + 1) * N, c * N:(c + 1) * N, 3] = a
    sheet[:, :, :3] *= (sheet[:, :, 3:4] > 0.002)
    sheet = np.clip(sheet, 0.0, 1.0).astype(np.float32)

    img = bpy.data.images.new(A.name, G * N, G * N, alpha=True, float_buffer=False)
    img.colorspace_settings.name = "Non-Color"
    img.pixels.foreach_set(sheet[::-1].reshape(-1))
    path = os.path.join(OUT, "T_HTS_Smoke_%s.png" % A.name)
    img.filepath_raw = path
    img.file_format = "PNG"
    img.save()

    def preview(tint, bgc, name, tau_scale):
        light = (sheet[:, :, 0] + sheet[:, :, 1] + sheet[:, :, 2]) / 3.0
        tau = (sheet[:, :, 3:4] ** 2) * tau_scale
        a = 1.0 - np.exp(-tau)
        pv = bgc[None, None, :] * (1.0 - a) + (light[:, :, None] * np.array(tint, dtype=np.float32)[None, None, :]) * a
        pi = bpy.data.images.new(name, G * N, G * N, alpha=False, float_buffer=False)
        pi.colorspace_settings.name = "sRGB"
        buf = np.concatenate([np.clip(pv, 0, 1), np.ones((G * N, G * N, 1))], axis=2).astype(np.float32)
        pi.pixels.foreach_set(buf[::-1].reshape(-1))
        pi.filepath_raw = os.path.join(OUT, "preview_%s_%s.png" % (A.name, name))
        pi.file_format = "PNG"
        pi.save()

    preview((0.30, 0.28, 0.26), np.array([0.62, 0.72, 0.85], dtype=np.float32), "soot_dense", 3.0)      # a dense puff (each frame at its own full strength: the shape is what the preview shows)
    preview((0.30, 0.28, 0.26), np.array([0.62, 0.72, 0.85], dtype=np.float32), "soot_light", 1.2)
    preview((0.92, 0.92, 0.92), np.array([0.18, 0.22, 0.20], dtype=np.float32), "white", 2.0)
    info = {
        "name": A.name, "seed": A.seed, "grid": G, "tile_px": N, "frames": A.frames, "seconds": A.seconds, "tau_peak_unit": [float(p) for p in peaks],
        "channels": "R lit from the left, G right, B above (0..1); A = sqrt(tau / tau_peak_unit[frame]); tau_peak_unit[frame] is the optical depth of the densest pixel of the frame in units of the optical depth through the middle of the fresh puff (falls as (R0/R)^2 with the expansion)",
        "tile_width_m": [float(w) for w in widths], "r0_m": A.r0, "r1_m": A.r1, "lobes": A.lobes, "erode": A.erode, "ref_tau0": A.ref_tau0,
    }
    with open(os.path.join(OUT, "T_HTS_Smoke_%s.json" % A.name), "w") as fh:
        json.dump(info, fh, indent=1)
    print("HTSSMOKE done", path, flush=True)


tiles, widths, peaks = make()
write(tiles, widths, peaks)
