"""A slab from the shore side, from the right and from above, as colored boxes. Needs Pillow.
  python3 wip/side.py <file with one slab code> <out.png> [pixels per square]
"""
import base64, gzip, os, re, struct, sys, uuid
from PIL import Image, ImageDraw
A = {}
for l in open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "src", "core", "map_slab_pieces.inc")):
    m = re.match(r'\{"(\w+)", "([^"]+)", (.*?)\}', l)
    if m:
        f = [x.strip() for x in m[3].split(",")]
        A[m[2]] = (m[1], *map(float, f[:3]), f[3] == "true", *map(float, f[4:]))
b = gzip.decompress(base64.b64decode(open(sys.argv[1]).read().split()[-1]))
n = struct.unpack_from("<H", b, 6)[0]; o = 10; L = []; P = []
for i in range(n):
    L.append((str(uuid.UUID(bytes_le=b[o:o + 16])), struct.unpack_from("<H", b, o + 16)[0])); o += 20
for g, c in L:
    for _ in range(c):
        q = struct.unpack_from("<Q", b, o)[0]; o += 8
        k, w, h, d, prop, ox, oy, oz = A[g]
        x, y, z, r = (q & 0x3ffff) / 100, (q >> 18 & 0x3ffff) / 100, (q >> 36 & 0x3ffff) / 100, (q >> 54) % 24
        for _ in range(r // 6): ox, oz = oz, -ox
        if r // 6 % 2: w, d = d, w
        if prop: x += ox - w / 2; z += oz - d / 2; y += oy
        P.append((k, x, x + w, y, y + h, z, z + d))
COLORS = (("water", (90, 140, 175)), ("sail", (240, 236, 222)), ("jib", (240, 236, 222)), ("mast", (120, 85, 50)),
          ("shroud", (200, 170, 110)), ("stair", (230, 150, 60)), ("door", (200, 60, 50)), ("rail", (170, 120, 70)),
          ("hull", (140, 95, 58)), ("window", (210, 180, 110)), ("wall", (160, 115, 75)), ("grass", (110, 145, 75)),
          ("dungeon", (150, 150, 150)), ("floor", (190, 150, 105)), ("cannon", (60, 60, 70)), ("figure", (150, 60, 120)))
color = lambda k: next((c for w, c in COLORS if w in k), (100, 160, 120))
Q = int(sys.argv[3]) if len(sys.argv) > 3 else 26; G = 20
W, H, D = (max(p[i] for p in P) for i in (2, 4, 6))
im = Image.new("RGB", (int((W + D) * Q) + 3 * G, int((H + D) * Q) + 3 * G), (250, 250, 250)); d = ImageDraw.Draw(im)
def box(x0, y0, x1, y1, k):
    c = color(k); d.rectangle((x0, y0, x1, y1), fill=c, outline=tuple(int(v * .6) for v in c))
for k, x0, x1, y0, y1, z0, z1 in sorted(P, key=lambda p: -p[5]):
    box(G + x0 * Q, G + (H - y1) * Q, G + x1 * Q, G + (H - y0) * Q, k)
for k, x0, x1, y0, y1, z0, z1 in sorted(P, key=lambda p: p[2]):
    box(2 * G + (W + z0) * Q, G + (H - y1) * Q, 2 * G + (W + z1) * Q, G + (H - y0) * Q, k)
for k, x0, x1, y0, y1, z0, z1 in sorted(P, key=lambda p: p[4]):
    if not re.match("sail|jib|yard|shroud|mast_ladder", k):
        box(G + x0 * Q, 2 * G + (H + D - z1) * Q, G + x1 * Q, 2 * G + (H + D - z0) * Q, k)
im.save(sys.argv[2])
