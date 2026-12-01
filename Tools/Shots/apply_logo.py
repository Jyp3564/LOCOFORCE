# Lifts the LOCOFORCE lettering out of the user's reference picture (white letters on the sky) and lays it on the
# clean cover render, the katana's blade in front of it as in the reference.
#   python Tools/Shots/apply_logo.py <reference.webp> <clean_cover_2520x2000.png> <out_folder>
# Needs numpy, Pillow, scipy.
import sys
import numpy as np
from PIL import Image
from scipy import ndimage as ndi

ref_path, base_path, out = sys.argv[1], sys.argv[2], sys.argv[3]
ref = np.asarray(Image.open(ref_path).convert("RGB")).astype(np.int32)
base_img = Image.open(base_path).convert("RGB")
base = np.asarray(base_img).astype(np.float32)
H, W = base.shape[:2]
rh, rw = ref.shape[:2]

# --- the letters: pure white (the clouds stop at ~247), inside the logo's box, specks dropped
mn, mx = ref.min(axis=2), ref.max(axis=2)
box = np.zeros(mn.shape, bool)
box[78:338, 328:1088] = True
# (the picture is compressed: inside a letter, near its edge, the white dips under 249 in patches. So: the sure white as
# seeds, grown a few pixels into anything light - enough for the dips and the soft edge, too little to run off into a
# cloud that touches a letter)
seeds = (mn >= 249) & box
lab, n = ndi.label(seeds)
sizes = ndi.sum(seeds, lab, range(1, n + 1))
keep = np.zeros(n + 1, bool)
keep[1:] = sizes >= 120
seeds = keep[lab]
mask = ndi.binary_dilation(seeds, iterations=2, mask=(mn >= 215) & box)
# small holes left inside a letter (not the letters' own counters, which are far bigger)
hl, hn = ndi.label(~mask)
hs = ndi.sum(~mask, hl, range(1, hn + 1))
small = np.zeros(hn + 1, bool)
small[1:] = hs < 80
mask |= small[hl]

# --- where the blade crosses the letters in the reference they are hidden: a blade pixel with letter on both sides of
# the blade (across it) is letter too
blade = (mx < 150) & ((mx - mn) < 60) & box
d = np.array([0.82, 0.57])          # along the blade (x, y), down to the right
nrm = np.array([-d[1], d[0]])       # across it
fill = np.zeros_like(mask)
ys, xs = np.nonzero(ndi.binary_dilation(blade, iterations=4) & ~mask)
for k in range(2, 10):
    ax = np.clip(np.round(xs + nrm[0] * k).astype(int), 0, rw - 1)
    ay = np.clip(np.round(ys + nrm[1] * k).astype(int), 0, rh - 1)
    for j in range(2, 10):
        bx = np.clip(np.round(xs - nrm[0] * j).astype(int), 0, rw - 1)
        by = np.clip(np.round(ys - nrm[1] * j).astype(int), 0, rh - 1)
        hit = mask[ay, ax] & mask[by, bx]
        fill[ys[hit], xs[hit]] = True
mask |= fill
mask = ndi.binary_closing(mask, iterations=1)
print("letter pixels in the reference:", int(mask.sum()), "of them under the blade:", int(fill.sum()))

# --- up to the cover's size as outlines, not pixels (the lettering is straight edges and sharp corners; enlarged
# pixels came out wobbly): the letters' edge traced to a fraction of a pixel on how white the picture is there, each
# outline straightened (Douglas-Peucker), and the outlines filled again at the cover's size.
import contourpy
from PIL import ImageDraw, ImageChops

white = np.clip((mn - 170.0) / (250.0 - 170.0), 0.0, 1.0)
white *= ndi.binary_dilation(mask, iterations=2)
white = np.maximum(white, ndi.gaussian_filter(fill.astype(np.float32), 0.8) * 1.6).clip(0.0, 1.0)
white = np.maximum(white, seeds.astype(np.float32))  # (the sure white is letter, whatever the compression did)
white = ndi.gaussian_filter(white, 0.35)
TOL = float(sys.argv[4]) if len(sys.argv) > 4 else 1.2  # px of the reference an edge may be moved to straighten it
LEVEL = float(sys.argv[5]) if len(sys.argv) > 5 else 0.6  # how white counts as letter (higher: thinner letters, wider gaps)


def straighten(p, tol):
    """Douglas-Peucker on a closed outline."""
    def dp(a, b):
        if b <= a + 1:
            return []
        seg = p[b % len(p)] - p[a]
        ln = np.hypot(*seg)
        q = p[a + 1:b] - p[a]
        d = np.abs(q[:, 0] * seg[1] - q[:, 1] * seg[0]) / ln if ln > 1e-9 else np.hypot(q[:, 0], q[:, 1])
        i = int(d.argmax())
        if d[i] <= tol:
            return []
        m = a + 1 + i
        return dp(a, m) + [m] + dp(m, b)
    far = int(np.hypot(*(p - p[0]).T).argmax())
    idx = [0] + dp(0, far) + [far] + dp(far, len(p))
    return p[idx]


sys.setrecursionlimit(10000)
s = W / rw
top = (int(round(rh * s)) - H) // 2  # (the reference is a touch taller than the cover: centred)
ss = 4
lines = contourpy.contour_generator(z=white.astype(np.float64)).lines(LEVEL)
canvas = Image.new("1", (W * ss // 1, H * ss // 1), 0) if False else None
x0, x1, y0, y1 = 300, 1110, 60, 360  # the logo's box in the reference, with room
cw, ch = int((x1 - x0) * s * ss), int((y1 - y0) * s * ss)
acc = Image.new("1", (cw, ch), 0)
kept = 0
for ln in lines:
    p = np.asarray(ln, dtype=np.float64)
    if len(p) < 8:
        continue
    if np.allclose(p[0], p[-1]):
        p = p[:-1]
    area = 0.5 * abs(np.dot(p[:, 0], np.roll(p[:, 1], 1)) - np.dot(p[:, 1], np.roll(p[:, 0], 1)))
    if area < 25:
        continue
    q = straighten(p, TOL)
    if len(q) < 3:
        continue
    kept += 1
    pts = [((x + 0.5 - x0) * s * ss, (y + 0.5 - y0) * s * ss) for x, y in q]
    one = Image.new("1", (cw, ch), 0)
    ImageDraw.Draw(one).polygon(pts, fill=1)
    acc = ImageChops.logical_xor(acc, one)  # (even-odd: a counter inside a letter is cut out again)
print("outlines:", kept)
small = np.asarray(acc.convert("L").resize((cw // ss, ch // ss), Image.LANCZOS)).astype(np.float32) / 255.0
alpha = np.zeros((H, W), np.float32)
px, py = int(round(x0 * s)), int(round(y0 * s)) - top
hh, ww = min(small.shape[0], H - py), min(small.shape[1], W - px)
alpha[py:py + hh, px:px + ww] = small[:hh, :ww]

# --- its shadow: soft, dark blue, down to the right
shadow = ndi.gaussian_filter(np.roll(np.roll(alpha, 16, axis=0), 10, axis=1), 14.0) * 0.6
out_img = base * (1 - shadow[..., None]) + np.array([8.0, 34.0, 88.0]) * shadow[..., None]
out_img = out_img * (1 - alpha[..., None]) + 255.0 * alpha[..., None]

# --- the blade in front again: the base's dark, grey pixels near the letters
bmx, bmn = base.max(axis=2), base.min(axis=2)
near = ndi.binary_dilation(alpha > 0.05, iterations=6)
kat = (bmx < 175) & ((bmx - bmn) < 80) & near
kl, kn = ndi.label(kat)
if kn:
    ks = ndi.sum(kat, kl, range(1, kn + 1))
    kk = np.zeros(kn + 1, bool)
    kk[1:] = ks >= 400
    kat = kk[kl]
kat_a = ndi.gaussian_filter(ndi.binary_dilation(kat, iterations=2).astype(np.float32), 1.2)
out_img = out_img * (1 - kat_a[..., None]) + base * kat_a[..., None]
print("blade pixels put back in front:", int(kat.sum()))

res = Image.fromarray(np.clip(out_img, 0, 255).astype(np.uint8))
res.save(out + "/cover_logo_2520x2000.png")
res.resize((630, 500), Image.LANCZOS).save(out + "/cover_logo_630x500.png")
res.resize((1260, 1000), Image.LANCZOS).save(out + "/cover_logo_view.png")
# the lettering alone, for any other use
logo = np.dstack([np.full_like(alpha, 255), np.full_like(alpha, 255), np.full_like(alpha, 255), alpha * 255]).astype(np.uint8)
ys, xs = np.nonzero(alpha > 0.02)
Image.fromarray(logo[max(0, ys.min() - 20):ys.max() + 20, max(0, xs.min() - 20):xs.max() + 20], "RGBA").save(out + "/logo_white.png")
