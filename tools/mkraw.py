#!/usr/bin/env python3
"""
mkraw.py - make a Canon EOS 5D raw file (CR2) out of any picture.

There is no 5D Classic raw in this repository, and the tests need some. This
takes a linear-light picture, or draws a test card, and writes a file laid
out the way the camera writes one:

  IFD0  2496x1664 JPEG preview, EXIF and Canon's maker note
  IFD1  160x120 JPEG thumbnail
  IFD2  384x256 uncompressed picture in the sensor's own colors
  IFD3  4476x2954 12-bit Bayer data, lossless JPEG, two 2238-wide slices

The layout was read off a raw from the same generation of camera (an EOS
350D); the numbers that differ on the 5D come from dcraw's camera table. The
Huffman table is the one that camera uses.

    mkraw.py card out.cr2                 the built-in test card
    mkraw.py photo.tif out.cr2 --iso 400  a 16-bit linear sRGB picture

GPL-2.0-or-later. Part of Filmback.
"""
import argparse
import struct
import sys

import numpy as np

RAW_W, RAW_H = 4476, 2954
IMG_W, IMG_H = 4368, 2912
BLACK, WHITE = 128, 3692                    # dcraw: maximum 0xe6c



def set_size(w, h):
    """Smaller frames with the same layout, so that tests run faster. The
    width must be a multiple of 4."""
    global RAW_W, RAW_H, IMG_W, IMG_H
    IMG_W, IMG_H, RAW_W, RAW_H = w, h, w + 108, h + 42


# XYZ (D65) to the 5D's sensor colors, from dcraw's adobe_coeff table.
CAM_XYZ = np.array([[6347, -479, -972],
                    [-8297, 15954, 2480],
                    [-1968, 2131, 7649]], float) / 10000
SRGB_XYZ = np.array([[0.4124564, 0.3575761, 0.1804375],
                     [0.2126729, 0.7151522, 0.0721750],
                     [0.0193339, 0.1191920, 0.9503041]])

# Code lengths and symbols of the 350D's table.
DHT_BITS = [0, 2, 2, 2, 3, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0]
DHT_VALS = [4, 5, 3, 6, 7, 2, 8, 0, 1, 9, 10, 12, 11]


# ---------------------------------------------------------------- scene

def srgb(x):
    x = np.clip(x, 0, 1)
    return np.where(x <= 0.0031308, 12.92 * x, 1.055 * x ** (1 / 2.4) - 0.055)


def unsrgb(x):
    x = np.asarray(x, float)
    return np.where(x <= 0.04045, x / 12.92, ((x + 0.055) / 1.055) ** 2.4)


def test_card(w=None, h=None):
    """A drawn scene: color patches, a gray ramp, fine detail, a lamp."""
    w, h = w or IMG_W, h or IMG_H
    y, x = np.mgrid[0:h, 0:w].astype(np.float32)
    u, v = x / w, y / h
    img = np.zeros((h, w, 3), np.float32)

    # sky to ground gradient behind everything
    sky = np.array([0.18, 0.32, 0.62], np.float32)
    haze = np.array([0.62, 0.60, 0.55], np.float32)
    k = np.clip(v / 0.55, 0, 1)[..., None]
    img[:] = sky * (1 - k) + haze * k
    ground = v > 0.55
    g = (0.5 + 0.5 * np.sin(x * 0.9 + 7 * np.sin(y * 0.013))
         * np.sin(y * 0.7 + 5 * np.sin(x * 0.021)))[..., None]
    grass = np.array([0.055, 0.13, 0.03], np.float32) * (0.55 + 0.9 * g)
    img[ground] = grass[ground]

    # 24 patches (sRGB values of the usual color chart)
    chart = [(115, 82, 68), (194, 150, 130), (98, 122, 157), (87, 108, 67),
             (133, 128, 177), (103, 189, 170), (214, 126, 44), (80, 91, 166),
             (193, 90, 99), (94, 60, 108), (157, 188, 64), (224, 163, 46),
             (56, 61, 150), (70, 148, 73), (175, 54, 60), (231, 199, 31),
             (187, 86, 149), (8, 133, 161), (243, 243, 242), (200, 200, 200),
             (160, 160, 160), (122, 122, 121), (85, 85, 85), (52, 52, 52)]
    px, py, ps = int(w * .04), int(h * .08), int(w * .052)
    for i, c in enumerate(chart):
        cx, cy = px + (i % 6) * ps, py + (i // 6) * ps
        img[cy + 6:cy + ps - 6, cx + 6:cx + ps - 6] = unsrgb(np.array(c) / 255)

    # gray ramp, eleven stops
    ry0, ry1 = int(h * .47), int(h * .53)
    ramp = 2.0 ** (-10 * (1 - u[ry0:ry1]))
    img[ry0:ry1] = ramp[..., None]

    # a zone plate: rings that get finer towards the edge
    zc = (int(w * .55), int(h * .27)); zr = int(h * .2)
    ys = slice(zc[1] - zr, zc[1] + zr); xs = slice(zc[0] - zr, zc[0] + zr)
    d2 = (x[ys, xs] - zc[0]) ** 2 + (y[ys, xs] - zc[1]) ** 2
    z = 0.28 + 0.24 * np.cos(np.pi * 0.42 * d2 / zr)
    m = d2 < zr * zr
    sub = img[ys, xs]; sub[m] = z[m][:, None]; img[ys, xs] = sub

    # saturated edges: red, green and blue bars that meet at thin lines
    bx, by, bw, bh = int(w * .72), int(h * .07), int(w * .24), int(h * .30)
    a = np.floor((x[by:by + bh, bx:bx + bw] - bx) * 0.8
                 + (y[by:by + bh, bx:bx + bw] - by) * 0.35)
    n = (a // 23).astype(int) % 5
    pal = unsrgb(np.array([[200, 30, 30], [240, 240, 235], [30, 70, 190],
                           [20, 130, 60], [240, 190, 40]]) / 255).astype(np.float32)
    img[by:by + bh, bx:bx + bw] = pal[n]

    # skin-toned ovals and a lamp that clips, for the glow
    for cx, cy, r, col, amp in ((.20, .76, .085, (205, 150, 125), 1.0),
                                (.38, .78, .075, (120, 78, 58), 1.0)):
        d = ((u - cx) / r) ** 2 + ((v - cy) / (r * 1.7)) ** 2
        shade = np.clip(1.15 - 0.7 * d, 0, 1)[..., None]
        m = d < 1
        img[m] = (unsrgb(np.array(col) / 255) * shade * amp)[m]
    d = np.sqrt((x - w * .70) ** 2 + (y - h * .74) ** 2)
    img[d < h * .10] = (0.02, 0.02, 0.022)
    lamp = d < h * .022
    img[lamp] = (6.0, 5.2, 3.6)
    for i in range(6):
        cx = w * (.84 + .025 * (i % 3)); cy = h * (.68 + .06 * (i // 3))
        img[(x - cx) ** 2 + (y - cy) ** 2 < 36] = (3.0, 3.0, 3.0)
    return img


# ------------------------------------------------------- sensor and noise

def to_sensor(rgb, iso, wb_kelvin_gain, seed, exposure):
    """Linear sRGB picture to a Bayer frame of 12-bit samples."""
    m = CAM_XYZ @ SRGB_XYZ
    m = m / m.sum(1, keepdims=True)              # white gives (1, 1, 1)
    cam = np.maximum(rgb.astype(np.float32) @ m.T.astype(np.float32), 0)
    gains = np.array(wb_kelvin_gain, np.float32) # what undoes the light
    cam = cam * exposure / gains
    pad_l, pad_t = sensor_borders()[0:2]
    pad_l -= pad_l % 2; pad_t -= pad_t % 2       # keep RGGB at the crop
    full = np.zeros((RAW_H, RAW_W, 3), np.float32)
    ph = min(RAW_H - pad_t, cam.shape[0]); pw = min(RAW_W - pad_l, cam.shape[1])
    full[pad_t:pad_t + ph, pad_l:pad_l + pw] = cam[:ph, :pw]
    # a few live rows and columns outside the crop, as the sensor has
    full[pad_t - 6:pad_t] = full[pad_t:pad_t + 1]
    full[pad_t + ph:] = full[pad_t + ph - 1:pad_t + ph]
    full[:, pad_l - 8:pad_l] = full[:, pad_l:pad_l + 1]
    full[:, pad_l + pw:] = full[:, pad_l + pw - 1:pad_l + pw]
    bay = np.empty((RAW_H, RAW_W), np.float32)
    bay[0::2, 0::2] = full[0::2, 0::2, 0]
    bay[0::2, 1::2] = full[0::2, 1::2, 1]
    bay[1::2, 0::2] = full[1::2, 0::2, 1]
    bay[1::2, 1::2] = full[1::2, 1::2, 2]
    rng = np.random.default_rng(seed)
    e_per_dn = 20.0 * 100 / iso                  # about 80,000 e- at ISO 100
    read = np.hypot(3.5 / e_per_dn, 1.6)
    s = bay * (WHITE - BLACK)
    s = s + rng.standard_normal(s.shape, np.float32) \
        * np.sqrt(np.maximum(s, 0) / e_per_dn + read ** 2)
    s[:pad_t - 6] = rng.standard_normal((pad_t - 6, RAW_W)) * read   # masked
    s[:, :pad_l - 8] = rng.standard_normal((RAW_H, pad_l - 8)) * read
    return np.clip(np.rint(s + BLACK), 0, WHITE).astype(np.uint16), cam


def sensor_borders():
    # left, top, right, bottom of the 4368x2912 picture inside the frame
    return 100, 38, 100 + IMG_W - 1, 38 + IMG_H - 1


# --------------------------------------------------------- lossless JPEG

def huff_codes():
    codes, code, k = {}, 0, 0
    for l in range(1, 17):
        for _ in range(DHT_BITS[l - 1]):
            codes[DHT_VALS[k]] = (code, l)
            code += 1; k += 1
        code <<= 1
    return codes


def pack_bits(vals, lens):
    """Concatenate values of the given bit lengths, most significant first."""
    off = np.zeros(len(lens) + 1, np.int64)
    np.cumsum(lens, out=off[1:])
    total = int(off[-1]); pad = -total % 8
    bits = np.ones(total + pad, np.uint8)
    for b in range(int(lens.max())):
        m = lens > b
        bits[off[:-1][m] + b] = (vals[m] >> (lens[m] - 1 - b)) & 1
    by = np.packbits(bits)
    ff = np.flatnonzero(by == 0xFF)
    return np.insert(by, ff + 1, 0).tobytes()


def ljpeg(raw):
    """Canon's arrangement: two 2238-wide slices, two components."""
    half = RAW_W // 2
    seq = np.concatenate([raw[:, :half].ravel(), raw[:, half:].ravel()])
    rows = seq.reshape(RAW_H, half, 2).astype(np.int32)
    pred = np.empty_like(rows)
    pred[:, 1:] = rows[:, :-1]
    pred[1:, 0] = rows[:-1, 0]
    pred[0, 0] = 1 << 11
    diff = (rows - pred).ravel()
    mag = np.abs(diff)
    ssss = np.zeros(diff.shape, np.int32)
    for b in range(13):
        ssss[mag >= (1 << b)] = b + 1
    codes = huff_codes()
    cv = np.zeros(17, np.int64); cl = np.zeros(17, np.int64)
    for s, (c, l) in codes.items():
        cv[s], cl[s] = c, l
    extra = np.where(diff < 0, diff + (1 << ssss) - 1, diff)
    vals = (cv[ssss] << ssss) | extra
    lens = cl[ssss] + ssss
    body = pack_bits(vals.astype(np.int64), lens.astype(np.int64))
    t = bytes(DHT_BITS) + bytes(DHT_VALS)
    dht = b'\x00' + t + b'\x01' + t
    return (b'\xff\xd8\xff\xc4' + struct.pack('>H', 2 + len(dht)) + dht
            + b'\xff\xc3' + struct.pack('>HBHHB', 14, 12, RAW_H, half, 2)
            + bytes([0, 0x11, 0, 1, 0x11, 0])
            + b'\xff\xda' + struct.pack('>HB', 10, 2)
            + bytes([0, 0x00, 1, 0x10, 1, 0, 0]) + body + b'\xff\xd9')


# What the 8 bits of the camera's small picture mean in light, from a 350D's
# raw: engine/develop.c has the same numbers.
SMALL_AT = [0, 20, 40, 60, 82, 105, 128, 150, 176, 200, 225, 255]
SMALL_IS = [0, 1606, 3015, 4457, 6291, 8454, 12124, 17039, 24576, 34734, 47186, 65535]


def small_picture(cam):
    """384 x 256 in the sensor's own colors, each dot the light of its place."""
    from PIL import Image
    c = np.clip(cam, 0, 1)
    dots = [np.asarray(Image.fromarray(c[..., i]).resize((384, 256), Image.BOX)) for i in range(3)]
    return np.rint(np.interp(np.stack(dots, -1) * 65535, SMALL_IS, SMALL_AT)).astype(np.uint8).tobytes()


# ------------------------------------------------------------------ TIFF

def ifd(entries, base, nxt):
    """Little-endian IFD at file offset `base`; big values follow it."""
    size = {1: 1, 2: 1, 3: 2, 4: 4, 5: 8, 7: 1}
    out = struct.pack('<H', len(entries))
    data, dpos = b'', base + 2 + 12 * len(entries) + 4
    for tag, ty, val in entries:
        if ty == 2:
            raw = val.encode() + b'\0'; n = len(raw)
        elif ty in (1, 7):
            raw = bytes(val); n = len(raw)
        elif ty == 3:
            v = val if isinstance(val, (list, tuple)) else [val]
            raw = struct.pack('<%dH' % len(v), *[int(q) & 0xFFFF for q in v]); n = len(v)
        elif ty == 4:
            v = val if isinstance(val, (list, tuple)) else [val]
            raw = struct.pack('<%dI' % len(v), *v); n = len(v)
        else:
            v = val if isinstance(val, list) else [val]
            raw = b''.join(struct.pack('<II', *q) for q in v); n = len(v)
        if len(raw) <= 4:
            out += struct.pack('<HHI', tag, ty, n) + raw.ljust(4, b'\0')
        else:
            out += struct.pack('<HHII', tag, ty, n, dpos + len(data))
            data += raw + (b'\0' if len(raw) & 1 else b'')
        assert size[ty]
    return out + struct.pack('<I', nxt) + data


def make_cr2(rgb, iso=100, gains=(2.05, 1.0, 1.52), seed=1, exposure=1.0,
             number=1, when='2026:12:22 23:14:00', preview_only=False,
             shutter=(1, 250), fnum=(56, 10), ifds_first=False, small_preview=False):
    from io import BytesIO
    from PIL import Image

    raw, cam = to_sensor(rgb, iso, gains, seed, exposure)
    disp = (srgb(np.clip(rgb * exposure, 0, 1)) * 255 + .5).astype(np.uint8)
    im = Image.fromarray(disp)

    def jpg(size, q):
        b = BytesIO()
        im.resize(size, Image.BOX if size[0] < 600 else Image.LANCZOS) \
          .save(b, 'JPEG', quality=q, subsampling=1)
        return b.getvalue()

    preview, thumb = jpg((624, 416) if small_preview else (2496, 1664), 92), jpg((160, 120), 80)
    small = small_picture(cam)
    strip = ljpeg(raw)

    l, t, r, b = sensor_borders()
    wb = [int(round(1024 * gains[0])), 1024, 1024, int(round(1024 * gains[2]))]
    color = [0] * 796
    color[0] = 1
    for p in range(8):                       # as shot, then the presets
        color[63 + p * 5:63 + p * 5 + 5] = wb + [5200]
    maker_entries = [
        (0x0001, 3, [92, 2, 0, 4] + [0] * 42),
        (0x0004, 3, [68] + [0] * 33),
        (0x0006, 2, 'Canon EOS 5D'),
        (0x0007, 2, 'Firmware 1.1.1'),
        (0x0009, 2, 'unknown'),
        (0x0010, 4, 0x80000213),
        (0x00e0, 3, [34, RAW_W, RAW_H, 1, 1, l, t, r, b] + [0] * 8),
        (0x4001, 3, color),
    ]
    # Fixed positions, worked out back to front.
    ifd0_at, exif_at, maker_at = 16, 0x120, 0x300
    maker = ifd(maker_entries, maker_at, 0)
    n1, n2, n3 = 2 + 24 + 4, 2 + 12 * 9 + 4 + 6, 2 + 12 * 5 + 4 + 6
    even = lambda n: n + (n & 1)
    if ifds_first:                           # how Canon's later cameras do it
        ifd1_at = even(maker_at + len(maker))
        ifd2_at = ifd1_at + n1
        ifd3_at = ifd2_at + n2
        prev_at = (ifd3_at + n3 + 255) & ~255
        thumb_at = prev_at + even(len(preview))
        small_at = thumb_at + even(len(thumb))
        strip_at = small_at + len(small)
    else:                                    # how the 350D does it
        prev_at = (maker_at + len(maker) + 255) & ~255
        ifd1_at = prev_at + even(len(preview))
        thumb_at = ifd1_at + n1
        ifd2_at = thumb_at + even(len(thumb))
        small_at = ifd2_at + n2
        ifd3_at = small_at + len(small)
        strip_at = ifd3_at + n3

    exif = ifd([(0x829a, 5, shutter), (0x829d, 5, fnum),
                (0x8822, 3, 3), (0x8827, 3, iso),
                (0x9000, 7, b'0221'), (0x9003, 2, when), (0x9004, 2, when),
                (0x920a, 5, (50, 1)),
                (0x927c, 7, b'\0' * 5)], exif_at, 0)
    k = exif.index(struct.pack('<HH', 0x927c, 7))
    exif = exif[:k] + struct.pack('<HHII', 0x927c, 7, len(maker), maker_at) + exif[k + 12:]
    ifd0 = ifd([(0x0100, 3, 2496), (0x0101, 3, 1664), (0x0102, 3, [8, 8, 8]),
                (0x0103, 3, 6), (0x010f, 2, 'Canon'), (0x0110, 2, 'Canon EOS 5D'),
                (0x0111, 4, prev_at), (0x0112, 3, 1), (0x0117, 4, len(preview)),
                (0x011a, 5, (72, 1)), (0x011b, 5, (72, 1)), (0x0128, 3, 2),
                (0x0132, 2, when), (0x8769, 4, exif_at)], ifd0_at, ifd1_at)
    assert ifd0_at + len(ifd0) <= exif_at and exif_at + len(exif) <= maker_at
    ifd1 = ifd([(0x0201, 4, thumb_at), (0x0202, 4, len(thumb))], ifd1_at, ifd2_at)
    ifd2 = ifd([(0x0100, 3, 384), (0x0101, 3, 256), (0x0102, 3, [8, 8, 8]),
                (0x0103, 3, 6), (0x0106, 3, 2), (0x0111, 4, small_at),
                (0x0115, 3, 3), (0x0116, 3, 256), (0x0117, 4, len(small))],
               ifd2_at, ifd3_at)
    ifd3 = ifd([(0x0103, 3, 6), (0x0111, 4, strip_at), (0x0117, 4, len(strip)),
                (0xc5d8, 4, 1), (0xc640, 3, [1, RAW_W // 2, RAW_W // 2])],
               ifd3_at, 0)

    out = bytearray(strip_at + len(strip))
    out[0:16] = b'II*\0' + struct.pack('<I', 16) + b'CR\x02\0' + struct.pack('<I', ifd3_at)
    for at, blob in ((ifd0_at, ifd0), (exif_at, exif), (maker_at, maker),
                     (prev_at, preview), (ifd1_at, ifd1), (thumb_at, thumb),
                     (ifd2_at, ifd2), (small_at, small), (ifd3_at, ifd3),
                     (strip_at, strip)):
        out[at:at + len(blob)] = blob
    return bytes(out), raw


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[1])
    ap.add_argument('scene', help='"card", or a linear picture (.npy or 16-bit)')
    ap.add_argument('out')
    ap.add_argument('--iso', type=int, default=100)
    ap.add_argument('--exposure', type=float, default=1.0)
    ap.add_argument('--seed', type=int, default=1)
    a = ap.parse_args()
    if a.scene == 'card':
        rgb = test_card()
    elif a.scene.endswith('.npy'):
        rgb = np.load(a.scene).astype(np.float32)
    else:
        from PIL import Image
        rgb = np.asarray(Image.open(a.scene)).astype(np.float32)
        rgb /= 65535 if rgb.max() > 255 else 255
    data, _ = make_cr2(rgb, a.iso, seed=a.seed, exposure=a.exposure)
    with open(a.out, 'wb') as f:
        f.write(data)
    print('%s: %d bytes' % (a.out, len(data)), file=sys.stderr)


if __name__ == '__main__':
    main()
