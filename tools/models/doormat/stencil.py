# Builds the doormat stencil as interlocking tiles (lap joints) that fit the A1 bed.
import runpy, os, sys, numpy as np, cv2, manifold3d as m3
HERE = os.path.dirname(os.path.abspath(__file__))
if os.environ.get('MASK'):
    mask = np.load(os.environ['MASK']); PX = 4; W, H = mask.shape[1]/PX, mask.shape[0]/PX
else:
    g = runpy.run_path(os.path.join(HERE, 'design.py')); mask, PX, W, H = g['mask'], g['PX'], g['W'], g['H']
T = float(os.environ.get("THICK", 1.2)); HALF = T/2; LAP = 10.0; CL = 0.2; NX, NY = 3, 2
OUT = os.environ.get('OUT', '/home/user/vf1-recomp/build/exports/doormat/')
# paint areas -> polygons in mm (y up)
cs, hier = cv2.findContours(mask.astype(np.uint8), cv2.RETR_CCOMP, cv2.CHAIN_APPROX_NONE)
polys = []
for c in cs:
    c = cv2.approxPolyDP(c, 0.6, True)[:, 0, :].astype(float)
    if len(c) >= 3: polys.append(np.c_[(c[:, 0] + 0.5)/PX, H - (c[:, 1] + 0.5)/PX])
paint = m3.CrossSection(polys, m3.FillRule.EvenOdd)
sq = lambda x0, y0, x1, y1: m3.CrossSection.square([x1-x0, y1-y0]).translate([x0, y0])
box = lambda x0, y0, x1, y1, z0, z1: m3.Manifold.cube([x1-x0, y1-y0, z1-z0]).translate([x0, y0, z0])
TW, TH = W/NX, H/NY
tiles = []
for j in range(NY):
    for i in range(NX):
        x0, y0, x1, y1 = i*TW, j*TH, (i+1)*TW, (j+1)*TH
        edges = [(e, n) for e, n in (('L', i > 0), ('R', i < NX-1), ('B', j > 0), ('T', j < NY-1)) if n]
        even = (i + j) % 2 == 0
        solid = box(x0, y0, x1, y1, 0, T)
        for e, _ in edges:
            if even:   # tongue: lower half sticks out under the neighbour
                r = {'L': (x0-LAP+CL, y0, x0, y1), 'R': (x1, y0, x1+LAP-CL, y1), 'B': (x0, y0-LAP+CL, x1, y0), 'T': (x0, y1, x1, y1+LAP-CL)}[e]
                solid = solid + box(*r[:2], *r[2:], 0, HALF)
            else:      # rebate: lower half removed where the neighbour's tongue goes
                r = {'L': (x0-1, y0-1, x0+LAP, y1+1), 'R': (x1-LAP, y0-1, x1+1, y1+1), 'B': (x0-1, y0-1, x1+1, y0+LAP), 'T': (x0-1, y1-LAP, x1+1, y1+1)}[e]
                solid = solid - box(*r[:2], *r[2:], -1, HALF + 0.05)
        cut = paint.extrude(T + 2).translate([0, 0, -1])
        t = solid - cut
        n = len(t.decompose())
        if not even: t = t.mirror([0, 0, 1]).translate([0, 0, T])          # print with the rebates on the plate
        k = j*NX + i + 1
        name = f'doormat_tile_{k}'
        tiles.append((name, t, even, n))
        mesh = t.to_mesh(); V = np.asarray(mesh.vert_properties)[:, :3]; F = np.asarray(mesh.tri_verts)
        np.savez(OUT + name + '.npz', V=V, F=F)
        bb = t.bounding_box(); print(name, 'row', j+1, 'col', i+1, 'size', round(bb[3]-bb[0]), 'x', round(bb[4]-bb[1]), 'pieces', n, 'vol cm3', round(t.volume()/1000, 1))
