"""Kumaon map constants: how real Kumaon becomes the game world (Docs/KUMAON_MAP.md is the reasoning).

Game axes = Unreal axes: +X east, +Y south, +Z up, metres here (Unreal uses cm). Game (0, 0) is real (LAT0, LON0).
"""
import numpy as np
import geo

H_SCALE = 19.0          # real metres per game metre, horizontally (ETS2-like, producer 2026-10-14)
V_SCALE = 10.0          # real metres per game metre, vertically (keeps real 3-5 % ghats at 6-9 % in game)

# Unreal landscape: 32 x 32 components of 2 x 2 sections of 127 quads = 8129 vertices a side, 2 m apart
LS_SIZE = 8129
LS_QUAD_M = 2.0
LS_EXTENT_M = (LS_SIZE - 1) * LS_QUAD_M          # 16 256 m
LS_CORNER = -LS_EXTENT_M / 2.0                    # game x/y of vertex (0, 0): north-west corner
LS_ACTOR_Z_M = 400.0                              # landscape actor height; heights are stored relative to it
LS_ZSCALE = 160.0                                 # actor Z scale: +-256 x 160 cm = +-409.6 m around 400 m, 1.25 cm steps


def game_to_real_xy(gx, gy):
    """Game metres (x east, y south) -> real local metres (x east, y north)."""
    return np.asarray(gx) * H_SCALE, -np.asarray(gy) * H_SCALE


def real_xy_to_game(x, y):
    return np.asarray(x) / H_SCALE, -np.asarray(y) / H_SCALE


def latlon_to_game(lat, lon):
    x, y = geo.to_xy(lat, lon)
    return real_xy_to_game(x, y)


def game_to_latlon(gx, gy):
    x, y = game_to_real_xy(gx, gy)
    return geo.to_latlon(x, y)


def alt_to_game_z(alt_m):
    return np.asarray(alt_m) / V_SCALE


def game_z_to_alt(z_m):
    return np.asarray(z_m) * V_SCALE


def z_to_u16(z_m):
    """Game height (m above sea level / V_SCALE) -> Unreal landscape uint16."""
    # Unreal: world z (cm) = actor z + (v - 32768) * scale.z / 128
    v = 32768.0 + (np.asarray(z_m) - LS_ACTOR_Z_M) * 100.0 * 128.0 / LS_ZSCALE
    return np.clip(np.rint(v), 0, 65535).astype(np.uint16)


def u16_to_z(v):
    return LS_ACTOR_Z_M + (np.asarray(v, np.float64) - 32768.0) * LS_ZSCALE / 128.0 / 100.0


def vertex_xy(i, j):
    """Game x, y of landscape vertex column i, row j."""
    return LS_CORNER + np.asarray(i) * LS_QUAD_M, LS_CORNER + np.asarray(j) * LS_QUAD_M
