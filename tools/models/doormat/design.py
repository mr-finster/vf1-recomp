# Doormat stencil artwork: returns a paint mask (True = paint) at PX px/mm. Original artwork.
import numpy as np, math, os, sys
from PIL import Image, ImageDraw, ImageFont
W, H = (float(a) for a in (sys.argv[1:3] if len(sys.argv) > 2 else (600, 400)))
NAME = os.environ.get('MAT_NAME', 'Brenda')
PX = 4
HERE = os.path.dirname(os.path.abspath(__file__))
img = Image.new('L', (int(W*PX), int(H*PX)), 0); d = ImageDraw.Draw(img)
P = lambda x, y: (x*PX, (H-y)*PX)                          # mm (y up) -> px

def poly(pts, fill=255): d.polygon([P(*p) for p in pts], fill=fill)
def circ(x, y, r, fill=255): d.ellipse([P(x-r, y+r), P(x+r, y-r)], fill=fill)
def ell(x, y, rx, ry, fill=255): d.ellipse([P(x-rx, y+ry), P(x+rx, y-ry)], fill=fill)
def line(pts, w, fill=255):
    d.line([P(*p) for p in pts], fill=fill, width=int(w*PX), joint='curve')
    for p in pts: circ(*p, w/2, fill)
def rrect(x0, y0, x1, y1, r, fill=255): d.rounded_rectangle([P(x0, y1), P(x1, y0)], radius=r*PX, fill=fill)

def elephant(ox, oy, s=1.0, flip=False):
    """Original elephant silhouette, feet at (ox,oy), facing right (or left if flip), trunk raised."""
    f = (lambda x, y: (ox - x*s, oy + y*s)) if flip else (lambda x, y: (ox + x*s, oy + y*s))
    E = lambda x, y, rx, ry: d.ellipse(sorted_box(f(x-rx, y+ry), f(x+rx, y-ry)), fill=255)
    def sorted_box(a, b):
        (x0, y0), (x1, y1) = P(*a), P(*b); return [min(x0, x1), min(y0, y1), max(x0, x1), max(y0, y1)]
    E(0, 25, 22, 15)                                       # body
    E(19, 31, 11.5, 11)                                    # head
    for lx in (-15, -6.5, 6, 14):                          # legs
        line([f(lx, 3.5), f(lx, 18)], 7.5*s)
        line([f(lx-1.2, 1.8), f(lx+1.2, 1.8)], 3.6*s)          # foot
    tr = [(27, 30), (32.5, 30.5), (36, 36), (37.5, 43), (36.5, 49), (33.5, 51.5)]
    wd = [6.4, 5.8, 5.0, 4.3, 3.7, 3.3]
    for (a, wa), b in zip(zip(tr, wd), tr[1:]): line([f(*a), f(*b)], wa*s)   # raised trunk
    line([f(-21, 28), f(-24.5, 20), f(-25.5, 15)], 2.2*s); circ(*f(-25.5, 14), 2.0*s)   # tail + tuft
    line([f(6.5, 41.5), f(4.5, 33), f(7.5, 21.5)], 2.0*s, 0)  # ear line (gap that runs edge to edge)

def flower(x, y, r):
    for k in range(5):
        a = math.pi/2 + k*2*math.pi/5; circ(x + r*0.62*math.cos(a), y + r*0.62*math.sin(a), r*0.42)
    circ(x, y, r*0.36)
def heart(x, y, r):
    circ(x - r*0.5, y + r*0.25, r*0.55); circ(x + r*0.5, y + r*0.25, r*0.55)
    poly([(x - r*1.03, y + r*0.05), (x + r*1.03, y + r*0.05), (x, y - r*1.05)])

# --- border: elephant parade top and bottom, flowers down the sides
n = 7; M = 18; span = W - 2*M - 50
for i in range(n):
    x = M + 25 + span*(i + 0.5)/n - 6
    elephant(x, 14, 1.0)                                   # bottom row walks right
    elephant(W - x, H - 70, 1.0, flip=True)                # top row walks left (parade loop)
for k in range(4):
    yy = 100 + (H - 200)*k/3
    flower(26, yy, 9); flower(W - 26, yy, 9)
# --- dashed inner frame (dashes, so the middle stays connected)
x0, y0, x1, y1, r = 50, 82, W - 50, H - 82, 16
def frame_pts(step=0.5):
    pts = []
    segs = [((x0+r, y0), (x1-r, y0)), ((x1, y0+r), (x1, y1-r)), ((x1-r, y1), (x0+r, y1)), ((x0, y1-r), (x0, y0+r))]
    corners = [(x1-r, y0+r, -90), (x1-r, y1-r, 0), (x0+r, y1-r, 90), (x0+r, y0+r, 180)]
    for (a, b), (cx, cy, a0) in zip(segs, corners):
        L = math.dist(a, b); m = max(2, int(L/step))
        pts += [(a[0]+(b[0]-a[0])*t/m, a[1]+(b[1]-a[1])*t/m) for t in range(m)]
        m = int(math.pi*r/2/step)
        pts += [(cx + r*math.cos(math.radians(a0 + 90*t/m)), cy + r*math.sin(math.radians(a0 + 90*t/m))) for t in range(m)]
    return pts
fp = frame_pts(); per = 0.5; dash, gap = 14, 9; s = 0
for i in range(len(fp)):
    if (i*per) % (dash + gap) < dash and i + 1 < len(fp): line([fp[i], fp[i+1]], 4)
for (cx, cy) in ((x0+30, y0+30), (x1-30, y0+30), (x0+30, y1-30), (x1-30, y1-30)): flower(cx, cy, 10)
# --- the name
font = ImageFont.truetype(os.path.join(HERE, 'Pacifico-Regular.ttf'), int(118*PX))
bb = d.textbbox((0, 0), NAME, font=font); tw, th = bb[2]-bb[0], bb[3]-bb[1]
maxw = (x1 - x0 - 130)*PX
if tw > maxw:
    font = ImageFont.truetype(os.path.join(HERE, 'Pacifico-Regular.ttf'), int(118*PX*maxw/tw)); bb = d.textbbox((0, 0), NAME, font=font); tw, th = bb[2]-bb[0], bb[3]-bb[1]
d.text(((W*PX - tw)/2 - bb[0], (H*PX - th)/2 - bb[1] + 6*PX), NAME, font=font, fill=255)
cxl = (W*PX - tw)/2/PX - 22; cxr = W - cxl
heart(cxl, H/2, 9); heart(cxr, H/2, 9)
mask = np.array(img) > 127

# --- stencil bridges: every floating piece of stencil gets tied to the rest
import cv2
BR = float(os.environ.get('BRIDGE', 3.0))
def islands(m):
    n, lab = cv2.connectedComponents((~m).astype(np.uint8), connectivity=4)
    main = lab[0, 0]; return [(lab == k) for k in range(1, n) if k != main], lab, main
def bridge(sub, passes=200):
    """Tie every piece of stencil (False) in this array to the biggest one with short strips through the paint."""
    hw = int(BR*PX/2)
    for it in range(passes):
        n, lab = cv2.connectedComponents((~sub).astype(np.uint8), connectivity=4)
        if n <= 2: return it
        sizes = np.bincount(lab.ravel()); sizes[0] = 0
        sizes[lab[sub][0] if sub.any() else 0] = sizes[lab[sub][0]] if sub.any() else 0
        big = max((k for k in range(1, n) if not sub[lab == k].any()), key=lambda k: sizes[k])
        cand = [k for k in range(1, n) if k != big and not sub[lab == k].any()]
        I = lab == min(cand, key=lambda k: sizes[k])
        ys, xs = np.nonzero(I); best = None
        for cx in np.unique(xs)[len(np.unique(xs))//4: 3*len(np.unique(xs))//4 + 1: max(1, len(np.unique(xs))//8)]:
            for step in (-1, 1):
                col = ys[xs == cx]; y = col.min() if step < 0 else col.max(); y0 = y
                while 0 <= y < sub.shape[0] and (I[y, cx] or sub[y, cx]): y += step
                if 0 <= y < sub.shape[0] and abs(y - y0) < (best[0] if best else 1e9): best = (abs(y - y0), 'v', cx, y0, y)
        for cy in np.unique(ys)[len(np.unique(ys))//4: 3*len(np.unique(ys))//4 + 1: max(1, len(np.unique(ys))//8)]:
            for step in (-1, 1):
                row = xs[ys == cy]; x = row.min() if step < 0 else row.max(); x0 = x
                while 0 <= x < sub.shape[1] and (I[cy, x] or sub[cy, x]): x += step
                if 0 <= x < sub.shape[1] and abs(x - x0) < (best[0] if best else 1e9): best = (abs(x - x0), 'h', cy, x0, x)
        if best is None: sub[I] = True; continue          # nothing to tie it to inside this area: let it paint
        _, kind, c, a0, a1 = best; lo, hi = sorted((a0, a1))
        if kind == 'v': sub[lo:hi+1, max(0, c-hw):c+hw+1] = False
        else: sub[max(0, c-hw):c+hw+1, lo:hi+1] = False
    return passes
it = bridge(mask)
print('bridged in', it, 'passes')

# each print tile must also be one piece on its own: bridge again inside every tile
NX, NY = 3, 2
for j in range(NY):
    for i in range(NX):
        r0, r1 = int((H - (j+1)*H/NY)*PX), int((H - j*H/NY)*PX); c0, c1 = int(i*W/NX*PX), int((i+1)*W/NX*PX)
        bridge(mask[r0:r1, c0:c1])
