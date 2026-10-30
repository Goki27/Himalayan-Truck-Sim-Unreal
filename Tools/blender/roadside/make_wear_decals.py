"""Road wear decal textures (env gap #102 / #105), Blender headless, numpy only, no render:
  blender -b --factory-startup --python make_wear_decals.py -- <out_dir>
Writes T_HTS_Decal_<Name>_A.png (RGBA: colour + opacity) and _N.png (tangent normal) at 1024 px plus wear_decals_manifest.json (size in metres for the decal box,
roughness for the material). Everything is generated here (spectral noise, rasterised needles), no outside texture: no licence question.
All sizes and colours are [design] values from the reference photos (photos.md: potholes in bazaars and after monsoon, patches, pine-needle mats on chir
stretches, oil at stalls, skid marks on hairpins); listed as risks in GAP_LIST.md. Tests: check_wear_decals.py."""
import bpy, json, math, os, sys
import numpy as np

N = 1024


def fbm(n, beta, seed):
    """Spectral noise (power ~ 1/f^beta), normalised to 0..1, periodic."""
    rng = np.random.default_rng(seed)
    f = np.fft.fftfreq(n)[:, None] ** 2 + np.fft.fftfreq(n)[None, :] ** 2
    f[0, 0] = 1.0
    spec = (rng.normal(size=(n, n)) + 1j * rng.normal(size=(n, n))) / f ** (beta / 2)
    spec[0, 0] = 0
    x = np.real(np.fft.ifft2(spec))
    return (x - x.min()) / (x.max() - x.min())


def smooth(a, b, x):
    t = np.clip((x - a) / (b - a), 0.0, 1.0)
    return t * t * (3 - 2 * t)


def grid():
    v, u = np.mgrid[0:N, 0:N].astype(np.float32)
    return (u + 0.5) / N * 2 - 1, (v + 0.5) / N * 2 - 1


def border_window():
    """1 inside, 0 on an 8 px frame: no hard edge where the decal box ends."""
    u, v = grid(); d = np.minimum(1 - np.abs(u), 1 - np.abs(v)) * N / 2
    return smooth(8.0, 40.0, d)


def normal_from_height(h, strength):
    gy, gx = np.gradient(h)
    n = np.dstack([-gx * strength, -gy * strength, np.ones_like(h)])
    n /= np.linalg.norm(n, axis=2, keepdims=True)
    return n * 0.5 + 0.5


def save_png(rgba, path):
    img = bpy.data.images.new(os.path.basename(path), N, N, alpha=True)
    img.pixels.foreach_set(np.ascontiguousarray(rgba, dtype=np.float32).ravel())
    img.filepath_raw = path; img.file_format = 'PNG'; img.save()
    bpy.data.images.remove(img)


def pothole():
    u, v = grid(); r = np.sqrt(u * u + v * v)
    edge = 0.55 + 0.16 * (fbm(N, 2.6, 11) - 0.5)
    inside = smooth(edge + 0.03, edge - 0.03, r)
    ring = smooth(edge + 0.12, edge, r) * (1 - inside)                                   # broken, lighter rim of loose asphalt
    grit = fbm(N, 0.6, 12)
    col = np.dstack([np.full_like(r, 0.055)] * 3) * (0.8 + 0.5 * grit[..., None])        # wet dark bottom with gravel
    col = col * (1 - ring[..., None]) + ring[..., None] * np.array([0.16, 0.155, 0.15]) * (0.8 + 0.4 * grit[..., None])
    alpha = np.maximum(inside, ring * 0.85)
    height = -(1 - np.clip(r / edge, 0, 1) ** 2) * inside * 6.0 + grit * 0.6
    return col, alpha, height, 0.55, (1.2, 1.2), 'pothole 0.6-1.0 m across, 50-100 mm deep'


def patch():
    u, v = grid()
    n = fbm(N, 2.2, 21) - 0.5
    inside = smooth(0.82 + 0.10 * n, 0.76 + 0.10 * n, np.abs(u)) * smooth(0.72 + 0.10 * n, 0.66 + 0.10 * n, np.abs(v))
    grit = fbm(N, 0.7, 22)
    col = np.dstack([np.full_like(u, 0.09)] * 3) * (0.85 + 0.35 * grit[..., None])
    alpha = inside * 0.95
    height = inside * 1.5 + grit * 0.5
    return col, alpha, height, 0.7, (2.0, 1.2), 'tar patch, rolled premix, raised 5-10 mm'


def cracks():
    u, v = grid()
    n1 = fbm(N, 2.0, 31); n2 = fbm(N, 1.8, 32)
    lines = np.maximum(smooth(0.020, 0.0, np.abs(n1 - 0.5)), smooth(0.016, 0.0, np.abs(n2 - 0.5)) * (n1 > 0.45))
    blob = smooth(0.95, 0.55, np.sqrt(u * u + v * v))                                      # crack field fades out toward the edges
    alpha = lines * blob
    col = np.dstack([np.full_like(u, 0.035)] * 3)
    return col, alpha, -alpha * 4.0, 0.8, (2.0, 2.0), 'alligator / block cracking'


def oil():
    u, v = grid(); r = np.sqrt(u * u + (v * 1.2) ** 2)
    edge = 0.62 + 0.18 * (fbm(N, 2.4, 41) - 0.5)
    alpha = smooth(edge, edge - 0.20, r) * (0.75 + 0.25 * fbm(N, 1.5, 42))
    col = np.dstack([np.full_like(u, 0.022), np.full_like(u, 0.021), np.full_like(u, 0.020)])
    return col, alpha, np.zeros_like(u), 0.15, (1.5, 1.5), 'oil / diesel stain at stalls and parking'


def pine_needles():
    """Chir pine needles (20-30 cm, in threes) lying on the shoulder: thousands of thin segments, denser toward the verge side (v = +1)."""
    rng = np.random.default_rng(51)
    acc = np.zeros((N, N), np.float32); colacc = np.zeros((N, N, 3), np.float32)
    px_per_m = N / 3.0                                                                  # the decal is 3 m long
    k = 9000
    cv = rng.uniform(-1, 1, k) ** 1.0
    keep = rng.uniform(0, 1, k) < (0.35 + 0.65 * (cv + 1) / 2)                         # denser toward the verge
    cu = rng.uniform(-1, 1, k)[keep]; cv = cv[keep]
    ang = rng.uniform(0, math.pi, cu.size); L = rng.uniform(0.20, 0.28, cu.size) * px_per_m
    tone = rng.uniform(0.0, 1.0, cu.size)
    base = np.array([0.50, 0.27, 0.10]); dark = np.array([0.30, 0.17, 0.08])
    for t in np.linspace(-0.5, 0.5, 90):
        x = ((cu + 1) / 2 * N + np.cos(ang) * L * t).astype(int); y = ((cv + 1) / 2 * N + np.sin(ang) * L * t).astype(int)
        ok = (x >= 0) & (x < N) & (y >= 0) & (y < N)
        np.add.at(acc, (y[ok], x[ok]), 1.0)
        np.add.at(colacc, (y[ok], x[ok]), (base[None, :] * (1 - tone[ok, None]) + dark[None, :] * tone[ok, None]))
    cov = np.clip(acc, 0, 1)
    col = np.where(acc[..., None] > 0, colacc / np.maximum(acc[..., None], 1), base)
    soft = np.clip(acc / 1.0, 0, 1)
    under = fbm(N, 1.2, 52)                                                             # brown duff between the needles
    alpha = np.maximum(soft, 0.55 * smooth(0.35, 0.65, under) * smooth(-0.6, 0.4, grid()[1]))
    col = col * cov[..., None] + (1 - cov[..., None]) * np.array([0.33, 0.21, 0.11])
    return col, alpha, soft * 1.2, 0.85, (3.0, 1.5), 'chir pine needle mat on the shoulder (spring)'


def skid():
    u, v = grid()
    tracks = np.maximum(smooth(0.20, 0.12, np.abs(v - 0.45)), smooth(0.20, 0.12, np.abs(v + 0.45)))
    fade = smooth(1.0, -0.6, u) * (0.6 + 0.4 * fbm(N, 1.6, 61))
    alpha = tracks * fade * 0.75
    col = np.dstack([np.full_like(u, 0.03)] * 3)
    return col, alpha, np.zeros_like(u), 0.6, (4.0, 0.6), 'braking marks of a dual-tyre axle on a hairpin'


DECALS = dict(Pothole=pothole, Patch=patch, Cracks=cracks, OilStain=oil, PineNeedles=pine_needles, Skid=skid)


def build(out_dir):
    os.makedirs(out_dir, exist_ok=True)
    win = border_window(); man = dict(kit='wear_decals', units='m', px=N, decals={})
    for name, fn in DECALS.items():
        col, alpha, height, rough, size, note = fn()
        alpha = np.clip(alpha, 0, 1) * win
        lin = np.clip(col, 0, 1); srgb = np.where(lin <= 0.0031308, 12.92 * lin, 1.055 * lin ** (1 / 2.4) - 0.055)   # the PNG is 8-bit sRGB: raw linear values came out near black (frames 30 Oct)
        rgba = np.dstack([srgb, alpha])
        nrm = normal_from_height(height * win, 0.08)
        a_name, n_name = 'T_HTS_Decal_%s_A.png' % name, 'T_HTS_Decal_%s_N.png' % name
        save_png(rgba, os.path.join(out_dir, a_name)); save_png(np.dstack([nrm, np.ones_like(alpha)]), os.path.join(out_dir, n_name))
        man['decals'][name] = dict(albedo=a_name, normal=n_name, roughness=rough, size_m=list(size), note=note, source='generated (numpy), design values')
    json.dump(man, open(os.path.join(out_dir, 'wear_decals_manifest.json'), 'w'), indent=1)
    return man


if __name__ == '__main__':
    argv = sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else []
    m = build(argv[0] if argv else os.path.join(os.path.dirname(os.path.abspath(__file__)), 'road_accessories', 'decals'))
    print('DECALS', sorted(m['decals']))
