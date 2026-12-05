# Elephant yarn bowl: the body is the bowl, trunk curls up into the yarn guide. Original design.
import numpy as np, manifold3d as m3, math
M = m3.Manifold; CS = m3.CrossSection
OUT = '/home/user/vf1-recomp/build/exports/yarnbowl/'
SEG = 96
def revolve(pts): return M.revolve(CS([pts]), SEG)
def sph(c, r, s=(1, 1, 1)): return M.sphere(1, 48).scale([r*s[0], r*s[1], r*s[2]]).translate(c)
def tube(pts, rads, n=24):
    parts = []
    for (a, ra), (b, rb) in zip(zip(pts, rads), zip(pts[1:], rads[1:])):
        parts.append(M.hull(M.sphere(ra, n).translate(a) + M.sphere(rb, n).translate(b)))
    return M.batch_boolean(parts, m3.OpType.Add)
# ---- bowl body: belly bulges out, rim curls in to hold the yarn
R0, HB, T = 74.0, 92.0, 3.2
prof = [(0, 0), (36, 0), (55, 4), (68, 16), (74, 36), (74.5, 52), (71, 70), (64, 84), (58, 90), (55, 92)]
outer = revolve([(0, 0)] + prof[1:] + [(0, 92)])
inner = revolve([(0, 3.0)] + [(max(0, r - T), z + (T if z < 5 else 0)) for r, z in prof[1:-1]] + [(52, 92.5), (0, 92.5)])
inner = inner + M.cylinder(5, 52, 52, SEG).translate([0, 0, 90])
bowl = outer - inner
# ---- feet: four stout legs with toenail notches
feet = []
for a in (45, 135, 225, 315):
    x, y = 46*math.cos(math.radians(a)), 46*math.sin(math.radians(a))
    leg = M.cylinder(14, 13, 15, 48).translate([x, y, -10]) + sph([x, y, 4], 15, (1, 1, 0.5))
    feet.append(leg)
# ---- head at the front (+x): big, top just under the rim so the yarn runs over it into the trunk
HX, HZ = 80, 54
head = sph([HX, 0, HZ], 35, (0.95, 0.88, 0.98)) + sph([HX + 18, 0, HZ - 10], 22, (1, 0.75, 0.9))
ears = []
for sgn in (-1, 1):
    e = sph([0, 0, 0], 1, (6, 40, 44)).rotate([0, 0, sgn*28]).translate([HX - 14, sgn*38, HZ + 4])
    cup = sph([0, 0, 0], 1, (5, 34, 38)).rotate([0, 0, sgn*28]).translate([HX - 10, sgn*38, HZ + 4])
    ears.append(e - cup)
eyes = M.batch_boolean([sph([HX + 26, sgn*15, HZ + 12], 3.4) for sgn in (-1, 1)], m3.OpType.Add)
# trunk: from the face, a dip, then up in front and curling back to an open hook (8 mm gap to slip yarn in)
tp = [(HX + 30, 0, HZ - 14), (HX + 42, 0, HZ - 22), (HX + 54, 0, HZ - 16), (HX + 60, 0, HZ + 2), (HX + 60, 0, HZ + 24),
      (HX + 54, 0, HZ + 44), (HX + 42, 0, HZ + 56), (HX + 28, 0, HZ + 58), (HX + 18, 0, HZ + 52), (HX + 17, 0, HZ + 42), (HX + 23, 0, HZ + 35)]
tr = [13, 12, 11, 10, 9.2, 8.4, 7.6, 7.0, 6.5, 6.0, 5.6]
trunk = tube(tp, tr)
tusks = M.batch_boolean([tube([(HX + 28, sgn*12, HZ - 14), (HX + 38, sgn*15, HZ - 22), (HX + 46, sgn*15, HZ - 18)], [4.2, 3.2, 2.2]) for sgn in (-1, 1)], m3.OpType.Add)
tail = tube([(-72, 0, 62), (-82, 0, 50), (-84, 0, 38)], [3.5, 3, 2.6]) + sph([-84, 0, 35], 5, (0.8, 0.8, 1.2))
body = M.batch_boolean([bowl, head] + ears + feet + [trunk, tusks, tail], m3.OpType.Add) - eyes
body = body - inner                                              # keep the bowl interior clear
body = body ^ M.cube([400, 400, 300]).translate([-200, -200, -10])
body = body - M.cube([400, 400, 20]).translate([-200, -200, -30])   # flat feet on the plate
lo = body.bounding_box(); body = body.translate([0, 0, -lo[2]])
mesh = body.to_mesh(); np.savez(OUT + 'yarn_bowl.npz', V=np.asarray(mesh.vert_properties)[:, :3], F=np.asarray(mesh.tri_verts))
bb = body.bounding_box(); print('size', [round(bb[i+3]-bb[i]) for i in range(3)], 'parts', len(body.decompose()), 'vol cm3', round(body.volume()/1000))
