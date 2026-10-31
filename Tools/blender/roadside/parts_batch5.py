"""Roadside kit batch 5 (env gap, 31 Oct 2026): real overhead gantries, built as photographed. Placed by the roadside stage's rule G2 from Data/Furniture/RoadsideKit/gantries/<id>.json.
SM_HTS_Rd_Gantry_NH109_Kakrighat: the NH 109 board at Kakrighat (File:NH_109_at_Kakrighat.jpg, ArmouredCyborg, CC BY-SA 4.0; reference only, never in the project):
  a yellow header with "राष्ट्रीय राजमार्ग आपकी सेवा में सदैव तत्पर" and an NH plaque at each end over a green panel with a white border, three blocks side by side
  (Hindi over English, the km, an up arrow, white dashes between): Almora 23, Kausani 74, Bageshwar 101 (the photo's text and numbers).
  Sizes [photo estimate]: 12.6 x 1.91 m, header 0.68 m (pixel ratios of the photo scaled to the posts' span on a 7 m NH: gantries/nh109_kakrighat.json size_note).
  Frame: origin = the post axis line at the road centre, z = the board's lowest edge (the placer sets it 5.5 m over the road, IRC:67-2012 cl.4.7); the face looks at -X (the traffic it is read by).
  The text lies in the board's own plane order: back plate, colour fields in one plane (no z-fight), lettering 4 mm in front.
SM_HTS_Rd_GantryPost_R300: round steel column 0.30 m [photo estimate: 10 px of the 461 px board], light grey (photo), base plate and cap; origin on the ground at its axis, 7.5 m tall above
  the ground and 1.0 m below; the placer scales it in Z from its ground to just over the board's top.
The Hindi outlines: Data/Furniture/RoadsideKit/gantries/hindi/nh109_kakrighat.json (Tools/blender/hindi_outlines.ps1, the sign kit's Windows text engine)."""
import json, math, os
import hts_infra as H
from hts_infra import Part

LAYOUT = dict(gantry_board_bottom_m=5.5, gantry_post_lateral='0.6 m beyond the shoulder edge (IRC:67-2012 cl.4.2)')
GT = dict(w=12.6, h=1.91, header=0.68, border=0.035, inset=0.04, x_face=-0.21, thick=0.04, post_lat=5.78)   # post_lat: 3.5 lane + 1.5 shoulder + 0.6 (cl.4.2) + the 0.18 m base plate
GREEN = (0.03, 0.34, 0.20)       # the photo's NH green (teal in the sun); IRC:67-2012 Table 8.3: white on green for NH direction signs
YELLOW = (0.95, 0.66, 0.05)      # the header strip (photo)
GALV = (0.66, 0.68, 0.70)
POST_GREY = (0.72, 0.73, 0.72)   # the photo's light grey columns
WORDS = None
COLUMNS = (0.0, 0.3033, 0.6451, 1.0)   # the block edges as fractions of the board width [photo: separators at 280 and 595 px of the 922 px board]


def _words():
    global WORDS
    if WORDS is None:
        here = os.path.dirname(os.path.abspath(__file__))
        cands = [os.path.normpath(os.path.join(here, p, 'Data', 'Furniture', 'RoadsideKit', 'gantries', 'hindi', 'nh109_kakrighat.json')) for p in ('..', os.path.join('..', '..'), os.path.join('..', '..', '..'))]
        path = next((c for c in cands if os.path.exists(c)), None)
        if path is None: raise RuntimeError('gantries/hindi/nh109_kakrighat.json not found beside %s' % here)
        H.load_words(path); WORDS = path
    return WORDS


def _ink(key):
    polys, wem = H._words[key]
    vs = [v for pl in polys for _, v in pl]; us = [u for pl in polys for u, _ in pl]
    return min(vs), max(vs), min(us), max(us), wem


def hindi(p, M, key, u_left, v_bottom, ink_h, x, mat, centre=False):
    """A Hindi word whose ink is ink_h tall, its lowest ink on v_bottom, left ink edge at u_left (or centred on u_left)."""
    vmin, vmax, umin, umax, wem = _ink(key)
    em = ink_h / (vmax - vmin)
    if centre: u0 = u_left - 0.5 * (umin + umax) * em
    else: u0 = u_left - umin * em
    # add_text centres on the advance width: origin = the advance's middle
    H.add_text(p, '', (x, -(u0 + wem * em / 2), v_bottom - vmin * em), (0.0, -1.0), em, mat=mat, align='center', hindi=key, raise_m=0.004)
    return (umax - umin) * em


def latin(p, s, u, v, cap, x, mat, align='left', narrow=1.0):
    """Latin text: u = the left (or right / centre) end in the viewer's right axis, v the baseline; narrow < 1 condenses it (add_text scales along its reading direction)."""
    return H.add_text(p, s, (x, -u, v), (0.0, -narrow), cap, mat=mat, align=align, raise_m=0.004 / narrow)


def up_arrow(p, M, u, v0, v1, x, w=0.075, head_w=0.30, head_h=0.24):
    shaft = [(u - w / 2, v0), (u + w / 2, v0), (u + w / 2, v1 - head_h), (u - w / 2, v1 - head_h)]
    M.uvface(p, shaft, x - 0.004, 'ink')
    M.uvface(p, [(u - head_w / 2, v1 - head_h), (u + head_w / 2, v1 - head_h), (u, v1)], x - 0.004, 'ink')


def gantry_board(M, name='SM_HTS_Rd_Gantry_NH109_Kakrighat', lines=(('gt_kakrighat_almora', 'Almora', 23), ('gt_kakrighat_kausani', 'Kausani', 74), ('gt_kakrighat_bageshwar', 'Bageshwar', 101))):
    _words()
    p = Part(name); p.finish = dict(bevel=0.0, seg=1, subdiv=0.0, dirt=0.2)
    W, Hh, Hd, B, I, X = GT['w'], GT['h'], GT['header'], GT['border'], GT['inset'], GT['x_face']
    u0, u1, vp = -W / 2, W / 2, Hh - Hd                      # the panel from v = 0 to vp, the header from vp to Hh
    # the colour fields, one plane: the white border as four strips round the green field, the yellow header above
    o = (u0 + I, I, u1 - I, vp - I / 2); i = (o[0] + B, o[1] + B, o[2] - B, o[3] - B)
    M.uvface(p, [(u0, 0), (u1, 0), (u1, I), (u0, I)], X, 'paint', GREEN)                      # the green margin outside the border
    M.uvface(p, [(u0, vp - I / 2), (u1, vp - I / 2), (u1, vp), (u0, vp)], X, 'paint', GREEN)
    M.uvface(p, [(u0, I), (o[0], I), (o[0], vp - I / 2), (u0, vp - I / 2)], X, 'paint', GREEN)
    M.uvface(p, [(o[2], I), (u1, I), (u1, vp - I / 2), (o[2], vp - I / 2)], X, 'paint', GREEN)
    for a, b in (((o[0], o[1]), (o[2], i[1])), ((o[0], i[3]), (o[2], o[3])), ((o[0], i[1]), (i[0], i[3])), ((i[2], i[1]), (o[2], i[3]))):
        M.uvface(p, [(a[0], a[1]), (b[0], a[1]), (b[0], b[1]), (a[0], b[1])], X, 'paint', H.C['white'])
    M.uvface(p, [(i[0], i[1]), (i[2], i[1]), (i[2], i[3]), (i[0], i[3])], X, 'paint', GREEN)
    M.uvface(p, [(u0, vp), (u1, vp), (u1, Hh), (u0, Hh)], X, 'paint', YELLOW)
    M.plate_back(p, [(u0, 0), (u1, 0), (u1, Hh), (u0, Hh)], X, thick=GT['thick'])
    # the header: the slogan in black, centred, its ink 0.48 m [photo: it spans 49 % of the board]; an NH plaque at each end (white, black edge, "NH" over "109")
    hindi(p, M, 'gt_kakrighat_header', 0.0, vp + (Hd - 0.48) / 2, 0.48, X, 'inkb', centre=True)
    for s in (-1, 1):
        cu, cv, a = s * (W / 2 - 0.30), vp + Hd / 2, 0.20
        M.uvface(p, [(cu - a, cv - a), (cu + a, cv - a), (cu + a, cv + a), (cu - a, cv + a)], X - 0.002, 'paint', H.C['black'])
        M.uvface(p, [(cu - a + 0.02, cv - a + 0.02), (cu + a - 0.02, cv - a + 0.02), (cu + a - 0.02, cv + a - 0.02), (cu - a + 0.02, cv + a - 0.02)], X - 0.003, 'paint', H.C['white'])
        latin(p, 'NH', cu, cv + 0.03, 0.10, X, 'inkb', align='center')
        latin(p, '109', cu, cv - 0.14, 0.10, X, 'inkb', align='center')
    # the three blocks as the photo spaces them (separators at 30.3 % and 64.5 % of the board: the names differ in length) [photo: Hindi ink 0.40 (by its width: the
    # board's font is not Nirmala UI), English cap 0.30, km cap 0.40 narrowed to 0.8 (Inter's digits are wider than the board's), arrow 0.34-1.02 m over the board's lower edge;
    # the km's right end 0.85 m and the arrow 0.45 m inside the block's right end]
    edges = [u0 + f * W for f in COLUMNS]
    for k, (hk, en, km) in enumerate(lines):
        cl, cr = edges[k], edges[k + 1]
        hindi(p, M, hk, cl + 0.45, 0.72, 0.40, X, 'ink')
        latin(p, en, cl + 0.45, 0.40, 0.30, X, 'ink')
        latin(p, str(km), cr - 0.85, 0.52, 0.40, X, 'ink', align='right', narrow=0.8)
        up_arrow(p, M, cr - 0.45, 0.34, 1.02, X)
        if k:
            for v0 in (0.32, 0.80):
                M.uvface(p, [(cl - 0.02, v0), (cl + 0.02, v0), (cl + 0.02, v0 + 0.30), (cl - 0.02, v0 + 0.30)], X - 0.004, 'ink')
    # the brackets from the board's back to the posts (top and bottom), for the posts of this road (7 m NH, 1.5 m shoulders: cl.4.2 offsets)
    xb = X + GT['thick']
    for s in (-1, 1):
        for zc in (0.25, Hh - 0.25):
            p.box(xb, -0.15, s * GT['post_lat'] - 0.06, s * GT['post_lat'] + 0.06, zc - 0.05, zc + 0.05, 'metal', GALV)
    p.col(X, xb, u0, u1, 0.0, Hh)
    return p


def gantry_post(name='SM_HTS_Rd_GantryPost_R300', r=0.15, top=7.5, below=1.0):
    p = Part(name); p.finish = dict(bevel=0.004, seg=1, subdiv=0.5, dirt=0.5)
    p.cyl(0, 0, -below, top, r, 16, 'metal', POST_GREY, cap_top=False)
    p.cyl(0, 0, top, top + 0.02, r + 0.02, 16, 'metal', POST_GREY, cap_top=True, cap_bot=True)        # the cap
    p.box(-0.18, 0.18, -0.18, 0.18, 0.0, 0.025, 'metal', GALV)                                        # the base plate on its footing (its edge is the post's footprint for the placer)
    for sx in (-1, 1):
        for sy in (-1, 1): p.cyl(sx * 0.155, sy * 0.155, 0.025, 0.08, 0.016, 8, 'metal', GALV)         # anchor bolts at the plate's corners, clear of the column
    p.col(-r, r, -r, r, -below, top)
    return p


def add_all(A, M):
    me = A(gantry_board(M), 'sign', 'G2: NH 109 overhead board at Kakrighat as photographed (File:NH_109_at_Kakrighat.jpg); origin = road centre on the post line, z = the lowest board edge')
    A.__self__.pieces[me.name]['overhead'] = True
    A(gantry_post(), 'sign', 'G2: gantry column 0.30 m, origin on the ground; the placer scales it in Z to the board top')
