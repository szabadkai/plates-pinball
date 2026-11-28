"""Decode the autotest framebuffer dumps (sdmc:/wanderers_dump) into PNGs.

usage: /usr/bin/python3 tools/decode_dump.py <dump dir> <out dir>
Each .raw is u32 width, u32 height (240), then the RGB565 framebuffer, column-major
from the bottom-left. NNNNN_top/NNNNN_bot pairs become one image, top above bottom.
"""
import glob, os, struct, sys
from PIL import Image

def decode(path):
    d = open(path, 'rb').read()
    w, h = struct.unpack('<II', d[:8])
    px = struct.unpack('<%dH' % (w * h), d[8:8 + w * h * 2])
    img = Image.new('RGB', (w, h))
    out = img.load()
    for x in range(w):
        for y in range(h):
            v = px[x * h + (h - 1 - y)]
            out[x, y] = ((v >> 11) << 3, ((v >> 5) & 63) << 2, (v & 31) << 3)
    return img

src, dst = sys.argv[1], sys.argv[2]
os.makedirs(dst, exist_ok=True)
for top in sorted(glob.glob(os.path.join(src, '*_top.raw'))):
    n = os.path.basename(top)[:-8]
    t = decode(top)
    b = decode(top.replace('_top', '_bot'))
    img = Image.new('RGB', (400, 480))
    img.paste(t, (0, 0))
    img.paste(b, (40, 240))
    img.save(os.path.join(dst, n + '.png'))
    print(n)
