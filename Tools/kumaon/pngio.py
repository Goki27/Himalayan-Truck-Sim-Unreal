"""Minimal PNG reader / writer (numpy + zlib only): 8-bit grey / RGB / RGBA and 16-bit grey."""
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


def read_png(path):
    """8-bit, non-interlaced PNG (grey, RGB, RGBA, grey + alpha) -> uint8 array (h, w, channels). Row filters 0 and 2 are vectorised; 1, 3 and 4 run per byte
    (slow; our own files use filter 0)."""
    data = open(path, 'rb').read()
    if data[:8] != bytes.fromhex('89504e470d0a1a0a'): raise ValueError('not a PNG: ' + path)
    pos = 8; idat = []; ihdr = None
    while pos < len(data):
        ln, tag = struct.unpack('>I4s', data[pos:pos + 8])
        body = data[pos + 8:pos + 8 + ln]; pos += 12 + ln
        if tag == b'IHDR': ihdr = struct.unpack('>IIBBBBB', body)
        elif tag == b'IDAT': idat.append(body)
        elif tag == b'IEND': break
    w, h, depth, ctype, _, _, inter = ihdr
    if depth != 8 or inter != 0: raise ValueError('only 8-bit non-interlaced PNG: ' + path)
    ch = {0: 1, 2: 3, 3: 1, 4: 2, 6: 4}[ctype]
    stride = w * ch
    raw = np.frombuffer(zlib.decompress(b''.join(idat)), dtype=np.uint8).reshape(h, stride + 1)
    out = np.zeros((h, stride), dtype=np.uint8)
    prev = np.zeros(stride, dtype=np.int32)
    for y in range(h):
        f = int(raw[y, 0]); line = raw[y, 1:].astype(np.int32)
        if f == 0: cur = line
        elif f == 2: cur = (line + prev) & 255
        elif f == 1:
            cur = line.copy()
            for i in range(ch, stride): cur[i] = (cur[i] + cur[i - ch]) & 255
        elif f == 3:
            cur = line.copy()
            for i in range(stride):
                a = cur[i - ch] if i >= ch else 0
                cur[i] = (cur[i] + ((a + prev[i]) >> 1)) & 255
        elif f == 4:
            cur = line.copy()
            for i in range(stride):
                a = cur[i - ch] if i >= ch else 0; b = prev[i]; c = prev[i - ch] if i >= ch else 0
                pa = abs(b - c); pb = abs(a - c); pc = abs(a + b - 2 * c)
                pr = a if (pa <= pb and pa <= pc) else (b if pb <= pc else c)
                cur[i] = (cur[i] + pr) & 255
        else: raise ValueError('PNG filter %d' % f)
        out[y] = cur; prev = cur
    return out.reshape(h, w, ch)
