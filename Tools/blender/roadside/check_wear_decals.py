"""Tests of the road wear decal textures (Blender headless, numpy): blender -b --factory-startup --python-exit-code 1 --python check_wear_decals.py
Builds the decals into a temp folder (make_wear_decals.build) and checks every one: files exist, square power-of-two size, alpha = 0 on a 4 px border (no hard edge
where the decal box ends), alpha coverage inside the band of its kind, the normal map points up (z > 0) and is unit length, colour plausible (a pothole is darker
than a tar patch, oil is the darkest, pine needles are orange-brown), and a second build gives identical files (deterministic)."""
import bpy, os, sys, tempfile, hashlib
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
import make_wear_decals as W
R = []


def check(name, ok, detail=''):
    R.append(bool(ok)); print(('PASS  ' if ok else 'FAIL  ') + name + (('   ' + str(detail)) if detail != '' else ''))


def load(path):
    img = bpy.data.images.load(path); w, h = img.size
    a = np.array(img.pixels[:], dtype=np.float32).reshape(h, w, 4); bpy.data.images.remove(img)
    return a


COVER = {'Pothole': (0.10, 0.60), 'Patch': (0.25, 0.85), 'Cracks': (0.02, 0.30), 'OilStain': (0.10, 0.60), 'PineNeedles': (0.20, 0.80), 'Skid': (0.05, 0.50)}


def run():
    out = tempfile.mkdtemp(prefix='hts_decals_')
    man = W.build(out)
    check('six decals', sorted(man['decals']) == sorted(COVER), sorted(man['decals']))
    lum = {}
    for name, d in man['decals'].items():
        pa, pn = os.path.join(out, d['albedo']), os.path.join(out, d['normal'])
        check('files ' + name, os.path.exists(pa) and os.path.exists(pn))
        a = load(pa); n = load(pn)
        h, w = a.shape[:2]
        check('size ' + name, w == h and w & (w - 1) == 0 and w >= 512, (w, h))
        al = a[..., 3]
        border = np.concatenate([al[:4].ravel(), al[-4:].ravel(), al[:, :4].ravel(), al[:, -4:].ravel()])
        check('alpha 0 at the border ' + name, border.max() < 0.02, round(float(border.max()), 3))
        cov = float((al > 0.5).mean()); lo, hi = COVER[name]
        check('coverage %s in %.2f..%.2f' % (name, lo, hi), lo <= cov <= hi, round(cov, 3))
        v = n[..., :3] * 2 - 1
        check('normal up ' + name, float((v[..., 2] > 0).mean()) > 0.999, round(float((v[..., 2] > 0).mean()), 4))
        ln = np.linalg.norm(v, axis=2)
        check('normal unit ' + name, abs(float(ln.mean()) - 1.0) < 0.05, round(float(ln.mean()), 3))
        m = al > 0.5
        lum[name] = float((a[..., :3][m] @ np.array([0.2126, 0.7152, 0.0722])).mean()) if m.any() else 1.0
        check('size note ' + name, 0.3 <= d['size_m'][0] <= 5.0 and 0.3 <= d['size_m'][1] <= 5.0, d['size_m'])
    a = load(os.path.join(out, man['decals']['Patch']['albedo'])); m = a[..., 3] > 0.5
    med = float(np.median(a[..., 0][m])); want = 1.055 * 0.09 ** (1 / 2.4) - 0.055
    check('albedo stored sRGB-encoded (patch 0.09 linear)', abs(med - want) < 0.06, (round(med, 3), round(want, 3)))
    check('pothole darker than tar patch', lum['Pothole'] < lum['Patch'], (round(lum['Pothole'], 3), round(lum['Patch'], 3)))
    check('oil is the darkest', lum['OilStain'] <= min(lum.values()) + 1e-6, {k: round(v, 3) for k, v in lum.items()})
    a = load(os.path.join(out, man['decals']['PineNeedles']['albedo'])); m = a[..., 3] > 0.5
    rgb = a[..., :3][m].mean(axis=0)
    check('pine needles orange-brown (r > g > b)', rgb[0] > rgb[1] > rgb[2], [round(float(x), 3) for x in rgb])
    # deterministic: same seeds -> same files
    out2 = tempfile.mkdtemp(prefix='hts_decals2_'); W.build(out2)
    same = all(hashlib.md5(open(os.path.join(out, f), 'rb').read()).hexdigest() == hashlib.md5(open(os.path.join(out2, f), 'rb').read()).hexdigest()
               for f in os.listdir(out) if f.endswith('.png'))
    check('deterministic build', same)


if __name__ == '__main__':
    try: run()
    except Exception as ex:
        import traceback; traceback.print_exc(); check('runs without error', False, repr(ex))
    print('RESULT %d passed, %d failed' % (sum(R), len(R) - sum(R)))
    sys.exit(0 if all(R) else 1)
