"""Minimal PNG writer (numpy + zlib only): 8-bit grey/RGB and 16-bit grey."""
import struct, zlib
import numpy as np


def _chunk(tag, data):
    c = struct.pack('>I', len(data)) + tag + data
    return c + struct.pack('>I', zlib.crc32(tag + data) & 0xffffffff)


def write_png(path, img):
    a = np.asarray(img)
    if a.dtype == np.uint16:
        h, w = a.shape; ctype, depth = 0, 16
        raw = a.astype('>u2').tobytes(); stride = w * 2
    else:
        a = np.clip(a, 0, 255).astype(np.uint8)
        if a.ndim == 2: h, w = a.shape; ctype, depth, ch = 0, 8, 1
        else: h, w, ch = a.shape; ctype, depth = (2 if ch == 3 else 6), 8
        raw = a.tobytes(); stride = w * ch
    rows = b''.join(b'\x00' + raw[y * stride:(y + 1) * stride] for y in range(h))
    with open(path, 'wb') as f:
        f.write(b'\x89PNG\r\n\x1a\n')
        f.write(_chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, depth, ctype, 0, 0, 0)))
        f.write(_chunk(b'IDAT', zlib.compress(rows, 6)))
        f.write(_chunk(b'IEND', b''))
