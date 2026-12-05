# Shared stencil artwork primitives (original artwork). Canvas works in mm, y up.
import numpy as np, math, os
from PIL import Image, ImageDraw, ImageFont
HERE = os.path.dirname(os.path.abspath(__file__))

def catmull(pts, n=12, closed=True):
    P = np.array(pts, float); out = []
    m = len(P); rng = range(m) if closed else range(m-1)
    for i in rng:
        p0, p1, p2, p3 = P[(i-1) % m], P[i], P[(i+1) % m], P[(i+2) % m]
        if not closed:
            p0 = P[max(i-1, 0)]; p3 = P[min(i+2, m-1)]
        for t in np.linspace(0, 1, n, endpoint=False):
            t2, t3 = t*t, t*t*t
            out.append(0.5*((2*p1) + (-p0+p2)*t + (2*p0-5*p1+4*p2-p3)*t2 + (-p0+3*p1-3*p2+p3)*t3))
    if not closed: out.append(P[-1])
    return np.array(out)

class Canvas:
    def __init__(s, W, H, PX=4):
        s.W, s.H, s.PX = W, H, PX
        s.img = Image.new('L', (int(W*PX), int(H*PX)), 0); s.d = ImageDraw.Draw(s.img)
    def p(s, x, y): return (x*s.PX, (s.H-y)*s.PX)
    def poly(s, pts, fill=255): s.d.polygon([s.p(*q) for q in pts], fill=fill)
    def circ(s, x, y, r, fill=255): s.d.ellipse([s.p(x-r, y+r), s.p(x+r, y-r)], fill=fill)
    def line(s, pts, w, fill=255, caps=True):
        s.d.line([s.p(*q) for q in pts], fill=fill, width=max(1, int(w*s.PX)), joint='curve')
        if caps: s.circ(*pts[0], w/2, fill); s.circ(*pts[-1], w/2, fill)
    def text(s, txt, font, size, cx, cy, fill=255, maxw=None, spacing=0):
        f = ImageFont.truetype(os.path.join(HERE, font), int(size*s.PX))
        bb = s.d.textbbox((0, 0), txt, font=f)
        if maxw and bb[2]-bb[0] > maxw*s.PX:
            f = ImageFont.truetype(os.path.join(HERE, font), int(size*s.PX*maxw*s.PX/(bb[2]-bb[0]))); bb = s.d.textbbox((0, 0), txt, font=f)
        x, y = s.p(cx, cy)
        s.d.text((x-(bb[0]+bb[2])/2, y-(bb[1]+bb[3])/2), txt, font=f, fill=fill)
        return (bb[2]-bb[0])/s.PX, (bb[3]-bb[1])/s.PX
    def mask(s): return np.array(s.img) > 127

# ---------- elephant: smooth side silhouette, trunk raised, facing right; unit ~ mm at scale 1 (about 100 long, 78 tall)
BODY = [(-36, 2), (-36, 20), (-39, 30), (-38, 40), (-32, 49), (-20, 55), (-4, 57), (9, 56), (18, 61), (28, 64), (36, 61),
        (41, 55), (44, 49), (47, 54), (48.5, 62), (47.5, 70), (50, 75), (55, 74.5), (58, 68), (58.5, 58), (56, 48), (51, 40),
        (45, 35.5)]
BODY2 = [(39, 33), (33, 28), (30.5, 18), (30, 2), (20, 2), (20, 16), (13, 20), (0, 21), (-13, 20), (-20, 16), (-22, 2)]
def elephant(c, ox, oy, s=1.0, flip=False, blanket=False, ear=True):
    tf = (lambda x, y: (ox - x*s, oy + y*s)) if flip else (lambda x, y: (ox + x*s, oy + y*s))
    out = catmull(BODY + BODY2, 10)
    c.poly([tf(*q) for q in out])
    g = 2.2*s
    # leg separations (far legs shown by thin gaps)
    c.line([tf(-29, 1), tf(-29, 15)], g, 0); c.line([tf(23.5, 1), tf(24, 14)], g, 0)
    # toenails hint
    # ear: big flapping ear outlined by a gap line that starts and ends at the silhouette edge
    if ear:
        e = catmull([(20, 60), (9, 55), (4, 43), (6, 31), (14, 25), (23, 27), (26, 35)], 10, closed=False)
        c.line([tf(*q) for q in e], g*1.05, 0)
    # tusk: a cut-in from the mouth
    t = catmull([(41.5, 36.5), (46, 33), (51, 32)], 8, closed=False)
    c.line([tf(*q) for q in t], 2.6*s, 0)
    # tail
    tl = catmull([(-37, 37), (-42, 28), (-43, 18)], 8, closed=False); c.line([tf(*q) for q in tl], 2.0*s)
    c.poly([tf(-41.5, 19), tf(-44.5, 19), tf(-45, 13), tf(-40.5, 13)])
    if blanket:   # ceremonial blanket: scalloped hem + diamond pattern (gaps)
        hem = []
        for k in range(7):
            x0 = -26 + k*6.2
            hem += [(x0 + 3.1*(1 - math.cos(a))/1, 33 - 4.0*math.sin(a)) for a in np.linspace(0, math.pi, 8)]
        c.line([tf(-27, 54)] + [tf(-27, 35)] + [tf(*q) for q in hem] + [tf(17, 35), tf(14, 57)], g, 0, caps=False)
        for (x, y) in ((-17, 45), (-6, 45), (5, 45)):
            c.poly([tf(x, y+5), tf(x+3.5, y), tf(x, y-5), tf(x-3.5, y)], 0)
        for k in range(7): c.circ(*tf(-23 + k*6.2, 29.8), 1.25*s, 0)
